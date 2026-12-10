#!/usr/bin/env python3
"""Validate MPC Quest OS cartridge folders (zero external dependencies)."""

import json
import re
import struct
import sys
from pathlib import Path

ALLOWED_LICENSES = {"CC0-1.0", "MIT", "CC-BY-4.0", "CC-BY-SA-4.0"}
ALLOWED_MODES = {"beat_highway", "ear_echo", "layer_builder", "shortcut_dojo", "knob_lab", "chop_lab", "scale_lab"}
ALLOWED_SYNTHS = {
    "kick", "snare", "closed_hat", "open_hat", "clap", "rim",
    "tom_low", "tom_high", "chord1", "chord2", "bass", "perc", "ride",
}
ALLOWED_DOJO_BUTTONS = {
    "sample_select", "erase", "note_repeat", "chop", "sixteen_levels",
    "mute", "loop", "pad_bank", "pad_fx", "knob_fx", "sample", "seq",
    "tap_tempo", "pad",
}
ALLOWED_KNOBS = {"k1", "k2", "k3"}
ALLOWED_FX_PARAMS = {"lpf", "reso", "hpf", "pan", "gate_rate", "gate_depth"}
MAX_LESSONS = 24
MAX_DOJO_POOL = 128
MAX_KNOB_POOL = 64
MAX_CHOP_LESSONS = 8
MAX_CHOP_SLICES = 64
MAX_SCALE_LESSONS = 8
MAX_WAV_BYTES = 1024 * 1024
MAX_TOTAL_KIT_BYTES = 5 * 1024 * 1024


def is_int(val: object) -> bool:
    return isinstance(val, int) and not isinstance(val, bool)


def is_num(val: object) -> bool:
    return isinstance(val, (int, float)) and not isinstance(val, bool)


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


def validate_note_list(
    items: object,
    slot_key: str,
    max_slot: int,
    max_items: int,
    min_items: int,
    max_beat: float,
    prefix: str,
    errors: list[str],
) -> None:
    """Validate note/backing events for bounds, types, and sorted beat order."""
    if not isinstance(items, list) or not (min_items <= len(items) <= max_items):
        errors.append(f"{prefix}: must have {min_items}..{max_items} items")
        return
    prev_beat = -1.0
    label = "note" if slot_key == "pad" else "backing"
    for idx, entry in enumerate(items):
        if not isinstance(entry, dict):
            errors.append(f"{prefix} {label}[{idx}]: must be an object")
            continue
        b = entry.get("beat")
        s = entry.get(slot_key)
        if not is_num(b) or b < 0 or b >= max_beat:
            errors.append(f"{prefix} {label}[{idx}]: beat {b!r} out of [0, {max_beat})")
        elif b < prev_beat:
            errors.append(f"{prefix} {label}[{idx}]: beat {b} out of order (prev {prev_beat})")
        else:
            prev_beat = float(b)
        if not is_int(s) or not (0 <= s <= max_slot):
            errors.append(f"{prefix} {label}[{idx}]: {slot_key} {s!r} out of 0..{max_slot}")
        vel = entry.get("vel", 100)
        if not is_int(vel) or not (1 <= vel <= 127):
            errors.append(f"{prefix} {label}[{idx}]: vel {vel!r} out of 1..127")


def validate_shortcuts(shortcuts: object, prefix: str, errors: list[str]) -> int:
    """Validate Shortcut Dojo step entries and return step count."""
    if not isinstance(shortcuts, list) or not (1 <= len(shortcuts) <= MAX_DOJO_POOL):
        errors.append(f"{prefix}: shortcuts must have 1..{MAX_DOJO_POOL} items")
        return 0
    for idx, step in enumerate(shortcuts):
        if not isinstance(step, dict):
            errors.append(f"{prefix} shortcut[{idx}]: must be an object")
            continue
        for field, max_len in (("scenario", 42), ("feature", 20), ("hint", 16)):
            val = step.get(field)
            if not isinstance(val, str) or not (1 <= len(val) <= max_len):
                errors.append(f"{prefix} shortcut[{idx}]: {field} must be 1..{max_len} chars")
        for field, max_len in (("what", 90), ("when", 90)):
            if field in step:
                val = step.get(field)
                if not isinstance(val, str) or not (1 <= len(val) <= max_len):
                    errors.append(f"{prefix} shortcut[{idx}]: {field} must be 1..{max_len} chars")
        btn = step.get("button")
        if btn not in ALLOWED_DOJO_BUTTONS:
            errors.append(f"{prefix} shortcut[{idx}]: invalid button {btn!r}")
        elif btn == "pad":
            pad = step.get("pad")
            if not is_int(pad) or not (0 <= pad <= 15):
                errors.append(f"{prefix} shortcut[{idx}]: pad {pad!r} must be 0..15 when button='pad'")
        elif "pad" in step and step["pad"] != -1:
            errors.append(f"{prefix} shortcut[{idx}]: pad only allowed when button='pad'")
        if "shift" in step and not isinstance(step["shift"], bool):
            errors.append(f"{prefix} shortcut[{idx}]: shift must be boolean")
        if "time" in step:
            t = step["time"]
            if not is_num(t) or not (0.0 <= t <= 30.0):
                errors.append(f"{prefix} shortcut[{idx}]: time {t!r} out of [0, 30]")
        if "payoff" in step:
            po = step["payoff"]
            if not is_int(po) or not (0 <= po <= 12):
                errors.append(f"{prefix} shortcut[{idx}]: payoff {po!r} out of 0..12")
    return len(shortcuts)


def validate_targets(targets: object, prefix: str, errors: list[str]) -> int:
    """Validate Knob Lab target stages and return stage count."""
    if not isinstance(targets, list) or not (1 <= len(targets) <= MAX_KNOB_POOL):
        errors.append(f"{prefix}: targets must have 1..{MAX_KNOB_POOL} items")
        return 0
    prev_knobs: dict[str, float] = {}
    init_keys = ("init_lpf", "init_reso", "init_hpf", "init_pan", "init_gate_rate", "init_gate_depth")
    for idx, tgt in enumerate(targets):
        if not isinstance(tgt, dict):
            errors.append(f"{prefix} target[{idx}]: must be an object")
            continue
        for field, max_len in (("label", 24), ("cue", 40)):
            val = tgt.get(field)
            if not isinstance(val, str) or not (1 <= len(val) <= max_len):
                errors.append(f"{prefix} target[{idx}]: {field} must be 1..{max_len} chars")
        knob = tgt.get("knob")
        fx = tgt.get("fx")
        tval = tgt.get("target")
        if knob not in ALLOWED_KNOBS:
            errors.append(f"{prefix} target[{idx}]: invalid knob {knob!r}")
        if fx not in ALLOWED_FX_PARAMS:
            errors.append(f"{prefix} target[{idx}]: invalid fx {fx!r}")
        if not is_num(tval) or not (0.0 <= tval <= 1.0):
            errors.append(f"{prefix} target[{idx}]: target {tval!r} out of [0, 1]")
        if "tol" in tgt and (not is_num(tgt["tol"]) or not (0.02 <= tgt["tol"] <= 0.35)):
            errors.append(f"{prefix} target[{idx}]: tol {tgt['tol']!r} out of [0.02, 0.35]")
        if "hold" in tgt and (not is_num(tgt["hold"]) or not (0.1 <= tgt["hold"] <= 5.0)):
            errors.append(f"{prefix} target[{idx}]: hold {tgt['hold']!r} out of [0.1, 5.0]")
        if "headphones" in tgt and not isinstance(tgt["headphones"], bool):
            errors.append(f"{prefix} target[{idx}]: headphones must be boolean")
        for ik in init_keys:
            if ik in tgt and (not is_num(tgt[ik]) or not (0.0 <= tgt[ik] <= 1.0)):
                errors.append(f"{prefix} target[{idx}]: {ik} {tgt[ik]!r} out of [0, 1]")

        cur_knobs: dict[str, float] = {}
        if knob in ALLOWED_KNOBS and is_num(tval):
            cur_knobs[knob] = float(tval)

        opt2 = [k in tgt for k in ("knob2", "fx2", "target2")]
        if any(opt2):
            if not all(opt2):
                errors.append(f"{prefix} target[{idx}]: knob2, fx2, and target2 must all be provided together")
            else:
                k2, f2, v2 = tgt["knob2"], tgt["fx2"], tgt["target2"]
                if k2 not in ALLOWED_KNOBS or k2 == knob:
                    errors.append(f"{prefix} target[{idx}]: invalid or duplicate knob2 {k2!r}")
                if f2 not in ALLOWED_FX_PARAMS or f2 == fx:
                    errors.append(f"{prefix} target[{idx}]: invalid or duplicate fx2 {f2!r}")
                if not is_num(v2) or not (0.0 <= v2 <= 1.0):
                    errors.append(f"{prefix} target[{idx}]: target2 {v2!r} out of [0, 1]")
                if k2 in ALLOWED_KNOBS and is_num(v2):
                    cur_knobs[k2] = float(v2)

        for k, v in cur_knobs.items():
            if k in prev_knobs and abs(v - prev_knobs[k]) < 0.30:
                errors.append(
                    f"{prefix} target[{idx}]: {k} target {v} too close to previous stage ({prev_knobs[k]}; need >= 0.30 apart)"
                )
        prev_knobs = cur_knobs
    return len(targets)


def validate_chop(
    chop: object,
    defined_slots: set[int],
    prefix: str,
    errors: list[str],
) -> int:
    """Validate Chop Lab configuration and return slice count."""
    if not isinstance(chop, dict):
        errors.append(f"{prefix}: chop must be an object")
        return 0

    src_slot = chop.get("source_slot")
    if not is_int(src_slot) or not (0 <= src_slot <= 23):
        errors.append(f"{prefix} chop: source_slot {src_slot!r} must be integer 0..23")
    elif defined_slots and src_slot not in defined_slots:
        errors.append(f"{prefix} chop: source_slot {src_slot} not defined in kit/backing_kit")

    slices = chop.get("slices")
    if not isinstance(slices, list) or not (1 <= len(slices) <= 8):
        errors.append(f"{prefix} chop: slices must be a list of 1..8 items")
        return 0

    for idx, sl in enumerate(slices):
        if not isinstance(sl, dict):
            errors.append(f"{prefix} chop.slices[{idx}]: must be an object")
            continue
        lbl = sl.get("label")
        if not isinstance(lbl, str) or not (1 <= len(lbl) <= 11):
            errors.append(f"{prefix} chop.slices[{idx}]: label must be 1..11 chars")
        tms = sl.get("target_ms")
        if not is_num(tms) or not (0.0 <= tms <= 6000.0):
            errors.append(f"{prefix} chop.slices[{idx}]: target_ms {tms!r} out of [0, 6000]")
        if "end_ms" in sl:
            ems = sl["end_ms"]
            if not is_num(ems) or not (0.0 <= ems <= 6000.0):
                errors.append(f"{prefix} chop.slices[{idx}]: end_ms {ems!r} out of [0, 6000]")
            elif is_num(tms) and ems > 0 and ems <= tms:
                errors.append(f"{prefix} chop.slices[{idx}]: end_ms ({ems}) must exceed target_ms ({tms})")
        if "init_offset_ms" in sl:
            oms = sl["init_offset_ms"]
            if not is_num(oms) or not (-1000.0 <= oms <= 1000.0):
                errors.append(f"{prefix} chop.slices[{idx}]: init_offset_ms {oms!r} out of [-1000, 1000]")
            elif is_num(tms) and not (0.0 <= tms + oms <= 6000.0):
                errors.append(f"{prefix} chop.slices[{idx}]: target_ms + init_offset_ms ({tms + oms}) out of [0, 6000]")

    return len(slices)


def validate_scale(
    scale: object,
    defined_slots: set[int],
    prefix: str,
    errors: list[str],
) -> None:
    """Validate 16-Levels Scale Lab configuration."""
    if not isinstance(scale, dict):
        errors.append(f"{prefix}: scale must be an object")
        return

    base_slot = scale.get("base_slot")
    if not is_int(base_slot) or not (0 <= base_slot <= 23):
        errors.append(f"{prefix} scale: base_slot {base_slot!r} must be integer 0..23")
    elif defined_slots and base_slot not in defined_slots:
        errors.append(f"{prefix} scale: base_slot {base_slot} not defined in kit/backing_kit")

    sname = scale.get("scale_name")
    if not isinstance(sname, str) or not (1 <= len(sname) <= 19):
        errors.append(f"{prefix} scale: scale_name must be 1..19 chars")

    rname = scale.get("root_name")
    if not isinstance(rname, str) or not (1 <= len(rname) <= 5):
        errors.append(f"{prefix} scale: root_name must be 1..5 chars")

    if "scale_size" in scale:
        ss = scale["scale_size"]
        if not is_int(ss) or not (1 <= ss <= 12):
            errors.append(f"{prefix} scale: scale_size {ss!r} must be 1..12")

    if "monophonic" in scale and not isinstance(scale["monophonic"], bool):
        errors.append(f"{prefix} scale: monophonic must be boolean")

    chords = scale.get("chords")
    if not isinstance(chords, list) or not (1 <= len(chords) <= 4):
        errors.append(f"{prefix} scale: chords must be a list of 1..4 strings")
    else:
        for idx, ch in enumerate(chords):
            if not isinstance(ch, str) or not (1 <= len(ch) <= 9):
                errors.append(f"{prefix} scale.chords[{idx}]: must be 1..9 chars")

    semis = scale.get("semitones")
    if not isinstance(semis, list) or len(semis) != 16:
        errors.append(f"{prefix} scale: semitones must have exactly 16 integers")
    else:
        for idx, st in enumerate(semis):
            if not is_int(st) or not (-36 <= st <= 36):
                errors.append(f"{prefix} scale.semitones[{idx}]: {st!r} must be int -36..36")

    rpads = scale.get("root_pads")
    if not isinstance(rpads, list) or not (1 <= len(rpads) <= 16):
        errors.append(f"{prefix} scale: root_pads must be a list of 1..16 pad indices")
    else:
        for idx, p in enumerate(rpads):
            if not is_int(p) or not (0 <= p <= 15):
                errors.append(f"{prefix} scale.root_pads[{idx}]: {p!r} must be 0..15")

    fpads = scale.get("fifth_pads")
    if not isinstance(fpads, list) or len(fpads) > 16:
        errors.append(f"{prefix} scale: fifth_pads must be a list of 0..16 pad indices")
    else:
        for idx, p in enumerate(fpads):
            if not is_int(p) or not (0 <= p <= 15):
                errors.append(f"{prefix} scale.fifth_pads[{idx}]: {p!r} must be 0..15")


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
    seen_backing: set[int] = set()
    for idx, entry in enumerate(data.get("backing_kit", [])):
        slot = entry.get("slot")
        if not is_int(slot) or not (16 <= slot <= 23):
            errors.append(f"backing_kit[{idx}]: slot must be integer 16..23, got {slot!r}")
            continue
        if slot in seen_backing:
            errors.append(f"backing_kit[{idx}]: duplicate slot {slot}")
        seen_backing.add(slot)
        if "synth_fallback" in entry and entry["synth_fallback"] not in ALLOWED_SYNTHS:
            errors.append(f"backing_kit[{idx}]: unknown synth_fallback {entry['synth_fallback']!r}")
        sample = entry.get("sample", "")
        if sample:
            wav_path = (cart_dir / sample).resolve()
            try:
                wav_path.relative_to(cart_dir.resolve())
            except ValueError:
                errors.append(f"backing_kit[{idx}]: sample path escapes cartridge directory: {sample}")
                continue
            if not wav_path.is_file():
                errors.append(f"backing_kit[{idx}]: missing WAV file: {sample}")
            else:
                sz = wav_path.stat().st_size
                total_wav_bytes += sz
                if sz > MAX_WAV_BYTES:
                    errors.append(f"backing_kit[{idx}]: {sample} is {sz} bytes (max {MAX_WAV_BYTES})")
                wav_err = inspect_wav(wav_path)
                if wav_err:
                    errors.append(f"backing_kit[{idx}]: {sample}: {wav_err}")

    defined_slots = seen_pads | seen_backing

    if total_wav_bytes > MAX_TOTAL_KIT_BYTES:
        warnings.append(f"Total kit WAV size is {total_wav_bytes / (1024 * 1024):.2f} MB (recommended <= 5 MB)")

    lessons = data.get("lessons", [])
    if not isinstance(lessons, list) or not (1 <= len(lessons) <= MAX_LESSONS):
        errors.append(f"lessons must be a list of 1..{MAX_LESSONS} items")
    else:
        seen_ids: set[str] = set()
        total_dojo_steps = 0
        total_knob_targets = 0
        total_chop_lessons = 0
        total_chop_slices = 0
        total_scale_lessons = 0
        for lidx, lesson in enumerate(lessons):
            if not isinstance(lesson, dict):
                errors.append(f"lessons[{lidx}]: must be an object")
                continue
            lid = lesson.get("id", f"lesson-{lidx}")
            prefix = f"lessons[{lidx}] ({lid})"
            if lid in seen_ids:
                errors.append(f"lessons[{lidx}]: duplicate lesson id {lid!r}")
            seen_ids.add(lid)

            title = lesson.get("title", "")
            if not isinstance(title, str) or not (1 <= len(title) <= 32):
                errors.append(f"{prefix}: title must be 1..32 chars")
            subtitle = lesson.get("subtitle")
            if subtitle is not None and (not isinstance(subtitle, str) or len(subtitle) > 46):
                errors.append(f"{prefix}: subtitle exceeds 46 chars")
            tip = lesson.get("tip")
            if tip is not None and (not isinstance(tip, str) or len(tip) > 92):
                errors.append(f"{prefix}: tip exceeds 92 chars")
            tier = lesson.get("tier", 0)
            if not is_int(tier) or not (1 <= tier <= 4):
                errors.append(f"{prefix}: tier must be 1..4")
            mode = lesson.get("mode", "beat_highway")
            if mode not in ALLOWED_MODES:
                errors.append(f"{prefix}: invalid mode {mode!r}")
            bpm = lesson.get("bpm", 0)
            if not is_num(bpm) or not (40 <= bpm <= 220):
                errors.append(f"{prefix}: bpm must be 40..220")
            bars = lesson.get("bars", 0)
            if not is_int(bars) or not (1 <= bars <= 32):
                errors.append(f"{prefix}: bars must be 1..32")
                max_beat = 16.0
            else:
                max_beat = bars * 4.0

            if "backing" in lesson:
                validate_note_list(lesson["backing"], "slot", 23, 256, 0, max_beat, prefix, errors)

            if mode == "shortcut_dojo":
                total_dojo_steps += validate_shortcuts(lesson.get("shortcuts"), prefix, errors)
            elif mode == "knob_lab":
                total_knob_targets += validate_targets(lesson.get("targets"), prefix, errors)
            elif mode == "chop_lab":
                total_chop_lessons += 1
                sc = validate_chop(lesson.get("chop"), defined_slots, prefix, errors)
                total_chop_slices += sc
                max_slice_pad = max(0, sc - 1) if sc > 0 else 7
                validate_note_list(lesson.get("notes"), "pad", max_slice_pad, 512, 1, max_beat, prefix, errors)
            elif mode == "scale_lab":
                total_scale_lessons += 1
                validate_scale(lesson.get("scale"), defined_slots, prefix, errors)
                validate_note_list(lesson.get("notes"), "pad", 15, 512, 1, max_beat, prefix, errors)
            else:
                validate_note_list(lesson.get("notes"), "pad", 15, 512, 1, max_beat, prefix, errors)

        if total_dojo_steps > MAX_DOJO_POOL:
            errors.append(f"Total shortcut_dojo steps ({total_dojo_steps}) exceeds {MAX_DOJO_POOL}")
        if total_knob_targets > MAX_KNOB_POOL:
            errors.append(f"Total knob_lab targets ({total_knob_targets}) exceeds {MAX_KNOB_POOL}")
        if total_chop_lessons > MAX_CHOP_LESSONS:
            errors.append(f"Total chop_lab lessons ({total_chop_lessons}) exceeds {MAX_CHOP_LESSONS}")
        if total_chop_slices > MAX_CHOP_SLICES:
            errors.append(f"Total chop_lab slices ({total_chop_slices}) exceeds {MAX_CHOP_SLICES}")
        if total_scale_lessons > MAX_SCALE_LESSONS:
            errors.append(f"Total scale_lab lessons ({total_scale_lessons}) exceeds {MAX_SCALE_LESSONS}")

    return errors, warnings


def validate_index(carts_dir: Path) -> list[str]:
    """Validate cartridges/index.json manifest if present."""
    idx_path = carts_dir / "index.json"
    if not idx_path.is_file():
        return []
    errors: list[str] = []
    try:
        idx_data = json.loads(idx_path.read_text(encoding="utf-8"))
    except Exception as exc:
        return [f"index.json: invalid JSON: {exc}"]
    entries = idx_data.get("cartridges")
    if not isinstance(entries, list) or not (1 <= len(entries) <= 8):
        return ["index.json: cartridges must be a list of 1..8 entries"]
    for i, entry in enumerate(entries):
        if not isinstance(entry, dict):
            errors.append(f"index.json[{i}]: must be an object")
            continue
        slug = entry.get("slug", "")
        if not isinstance(slug, str) or not slug:
            errors.append(f"index.json[{i}]: missing slug")
            continue
        cjson = carts_dir / slug / "cartridge.json"
        if not cjson.is_file():
            errors.append(f"index.json[{i}]: missing {slug}/cartridge.json")
            continue
        for req in ("title", "author"):
            if not isinstance(entry.get(req), str) or not entry[req]:
                errors.append(f"index.json[{i}]: missing {req}")
    return errors


def main() -> int:
    carts_dir = Path(__file__).resolve().parent.parent / "cartridges"
    explicit = len(sys.argv) > 1
    targets = [Path(p) for p in sys.argv[1:]] or sorted(carts_dir.iterdir())
    failed = False
    if not explicit:
        idx_errors = validate_index(carts_dir)
        if idx_errors:
            failed = True
            for e in idx_errors:
                print(f"[FAIL] index.json: {e}")
        elif (carts_dir / "index.json").is_file():
            print("[PASS] index.json: valid cartridge manifest")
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
