#!/usr/bin/env python3
"""Validate MPC Quest OS cartridge folders (zero external dependencies)."""

import json
import re
import struct
import sys
from pathlib import Path

ALLOWED_LICENSES = {"CC0-1.0", "MIT", "CC-BY-4.0", "CC-BY-SA-4.0"}
ALLOWED_MODES = {"beat_highway", "ear_echo", "layer_builder", "shortcut_dojo", "knob_lab", "chop_lab"}
ALLOWED_SYNTHS = {
    "kick", "snare", "closed_hat", "open_hat", "clap", "rim",
    "tom_low", "tom_high", "chord1", "chord2", "bass", "perc", "ride",
}
MAX_WAV_BYTES = 1024 * 1024
MAX_TOTAL_KIT_BYTES = 5 * 1024 * 1024


def inspect_wav(path: Path) -> str | None:
    """Validate RIFF/WAVE header (supports 8/16/24-bit PCM and 32-bit IEEE float)."""
    data = path.read_bytes()
    if len(data) < 44 or data[0:4] != b"RIFF" or data[8:12] != b"WAVE":
        return "not a RIFF/WAVE file"

    pos = 12
    fmt = None
    has_data = False
    while pos + 8 <= len(data):
        cid = data[pos : pos + 4]
        csize = struct.unpack_from("<I", data, pos + 4)[0]
        pos += 8
        if cid == b"fmt " and csize >= 16 and pos + 16 <= len(data):
            audio_fmt, channels, sr, _, _, bits = struct.unpack_from("<HHIIHH", data, pos)
            fmt = (audio_fmt, channels, sr, bits)
        elif cid == b"data" and csize > 0:
            has_data = True
            break
        pos += csize + (csize & 1)

    if fmt is None or not has_data:
        return "missing fmt or data chunk"
    audio_fmt, channels, sr, bits = fmt
    if channels not in (1, 2):
        return f"unsupported channel count {channels} (must be 1 or 2)"
    if not (8000 <= sr <= 192000):
        return f"unsupported sample rate {sr}"
    if not ((audio_fmt == 1 and bits in (8, 16, 24)) or (audio_fmt == 3 and bits == 32)):
        return f"unsupported WAV format={audio_fmt} bits={bits} (use 8/16/24-bit PCM or 32-bit float)"
    return None


def validate_cartridge(cart_dir: Path) -> tuple[list[str], list[str]]:
    errors: list[str] = []
    warnings: list[str] = []

    manifest = cart_dir / "cartridge.json"
    if not manifest.is_file():
        return [f"Missing {manifest}"], warnings

    try:
        data = json.loads(manifest.read_text(encoding="utf-8"))
    except Exception as exc:
        return [f"Invalid JSON in {manifest}: {exc}"], warnings

    for field in ("id", "title", "author", "license", "version", "lessons"):
        if field not in data:
            errors.append(f"Missing required root field: {field}")

    if "id" in data and not re.match(r"^[a-z0-9][a-z0-9-]{1,46}$", str(data["id"])):
        errors.append(f"Invalid cartridge id: {data['id']!r} (use lowercase slug)")
    if "title" in data and len(str(data["title"])) > 44:
        errors.append("Cartridge title exceeds 44 characters")
    if "license" in data and data["license"] not in ALLOWED_LICENSES:
        errors.append(f"Unsupported license {data['license']!r}; use one of {sorted(ALLOWED_LICENSES)}")

    total_wav_bytes = 0
    seen_pads: set[int] = set()
    for idx, entry in enumerate(data.get("kit", [])):
        pad = entry.get("pad")
        if not isinstance(pad, int) or not (0 <= pad <= 15):
            errors.append(f"kit[{idx}]: pad must be integer 0..15, got {pad!r}")
            continue
        if pad in seen_pads:
            errors.append(f"kit[{idx}]: duplicate pad {pad}")
        seen_pads.add(pad)

        if "synth_fallback" in entry and entry["synth_fallback"] not in ALLOWED_SYNTHS:
            errors.append(f"kit[{idx}]: unknown synth_fallback {entry['synth_fallback']!r}")

        sample = entry.get("sample", "")
        if sample:
            wav_path = (cart_dir / sample).resolve()
            try:
                wav_path.relative_to(cart_dir.resolve())
            except ValueError:
                errors.append(f"kit[{idx}]: sample path escapes cartridge directory: {sample}")
                continue
            if not wav_path.is_file():
                errors.append(f"kit[{idx}]: missing WAV file: {sample}")
                continue
            sz = wav_path.stat().st_size
            total_wav_bytes += sz
            if sz > MAX_WAV_BYTES:
                errors.append(f"kit[{idx}]: {sample} is {sz} bytes (max {MAX_WAV_BYTES})")
            wav_err = inspect_wav(wav_path)
            if wav_err:
                errors.append(f"kit[{idx}]: {sample}: {wav_err}")

    # Validate backing_kit WAVs (slots 16..23)
    for idx, entry in enumerate(data.get("backing_kit", [])):
        slot = entry.get("slot")
        if not isinstance(slot, int) or not (16 <= slot <= 23):
            errors.append(f"backing_kit[{idx}]: slot must be integer 16..23, got {slot!r}")
            continue
        sample = entry.get("sample", "")
        if sample:
            wav_path = (cart_dir / sample).resolve()
            if not wav_path.is_file():
                errors.append(f"backing_kit[{idx}]: missing WAV file: {sample}")
            else:
                total_wav_bytes += wav_path.stat().st_size
                wav_err = inspect_wav(wav_path)
                if wav_err:
                    errors.append(f"backing_kit[{idx}]: {sample}: {wav_err}")

    if total_wav_bytes > MAX_TOTAL_KIT_BYTES:
        warnings.append(f"Total kit WAV size is {total_wav_bytes / (1024 * 1024):.2f} MB (recommended <= 5 MB)")

    lessons = data.get("lessons", [])
    if not isinstance(lessons, list) or not (1 <= len(lessons) <= 16):
        errors.append("lessons must be a list of 1..16 items")
    else:
        seen_ids: set[str] = set()
        for lidx, lesson in enumerate(lessons):
            lid = lesson.get("id", f"lesson-{lidx}")
            if lid in seen_ids:
                errors.append(f"lessons[{lidx}]: duplicate lesson id {lid!r}")
            seen_ids.add(lid)

            title = lesson.get("title", "")
            if not title or len(title) > 32:
                errors.append(f"lessons[{lidx}] ({lid}): title must be 1..32 chars")
            tier = lesson.get("tier", 0)
            if not isinstance(tier, int) or not (1 <= tier <= 4):
                errors.append(f"lessons[{lidx}] ({lid}): tier must be 1..4")
            mode = lesson.get("mode", "beat_highway")
            if mode not in ALLOWED_MODES:
                errors.append(f"lessons[{lidx}] ({lid}): invalid mode {mode!r}")
            bpm = lesson.get("bpm", 0)
            if not isinstance(bpm, (int, float)) or not (40 <= bpm <= 220):
                errors.append(f"lessons[{lidx}] ({lid}): bpm must be 40..220")
            bars = lesson.get("bars", 0)
            if not isinstance(bars, int) or not (1 <= bars <= 32):
                errors.append(f"lessons[{lidx}] ({lid}): bars must be 1..32")
            max_beat = bars * 4.0

            notes = lesson.get("notes", [])
            if not isinstance(notes, list) or not (1 <= len(notes) <= 512):
                errors.append(f"lessons[{lidx}] ({lid}): notes must have 1..512 items")
            else:
                for nidx, n in enumerate(notes):
                    b = n.get("beat")
                    p = n.get("pad")
                    if not isinstance(b, (int, float)) or b < 0 or b >= max_beat:
                        errors.append(f"lessons[{lidx}] ({lid}) note[{nidx}]: beat {b!r} out of [0, {max_beat})")
                    if not isinstance(p, int) or not (0 <= p <= 15):
                        errors.append(f"lessons[{lidx}] ({lid}) note[{nidx}]: pad {p!r} out of 0..15")
                    vel = n.get("vel", 100)
                    if not isinstance(vel, int) or not (1 <= vel <= 127):
                        errors.append(f"lessons[{lidx}] ({lid}) note[{nidx}]: vel {vel!r} out of 1..127")

    return errors, warnings


def main() -> int:
    targets = [Path(p) for p in sys.argv[1:]] or sorted((Path(__file__).resolve().parent.parent / "cartridges").iterdir())
    failed = False
    for target in targets:
        if not target.is_dir():
            continue
        errors, warnings = validate_cartridge(target)
        for w in warnings:
            print(f"[WARN] {target.name}: {w}")
        if errors:
            failed = True
            for e in errors:
                print(f"[FAIL] {target.name}: {e}")
        else:
            print(f"[PASS] {target.name}: valid MPC Quest cartridge")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
