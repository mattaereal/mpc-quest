#!/usr/bin/env python3
"""Generate upgraded multi-genre kits, lush backing loops, and Cartridge 03 (Modern Grooves).

Zero external dependencies (Python 3 stdlib only). Produces 44.1 kHz 16-bit mono PCM WAVs
with zero DC offset, analog soft clipping, and clean fades, then updates:
  - cartridges/01-day-one-beats/ (upgraded punchy drums, 3 new genre loops, Melodics-style Highway + varied Dojo tracks)
  - cartridges/03-modern-grooves/ (brand-new 909/Synthwave/Garage/Trap soundbank & 12 lessons)
  - cartridges/index.json (registers all 3 cartridges)
"""

from __future__ import annotations

import json
import math
import random
import struct
import wave
from pathlib import Path

SR = 44100
TWO_PI = 2.0 * math.pi
ROOT = Path(__file__).resolve().parent.parent


def midi_to_hz(note: float) -> float:
    return 440.0 * (2.0 ** ((note - 69.0) / 12.0))


def soft_clip(x: float, drive: float = 1.6) -> float:
    return math.tanh(x * drive) / math.tanh(drive)


def dc_block(buf: list[float]) -> list[float]:
    out = [0.0] * len(buf)
    x_prev = 0.0
    y_prev = 0.0
    r = 0.996
    for i, x in enumerate(buf):
        y = x - x_prev + r * y_prev
        out[i] = y
        x_prev = x
        y_prev = y
    return out


def one_pole_lp(buf: list[float], cutoff_hz: float) -> list[float]:
    rc = 1.0 / (TWO_PI * max(20.0, cutoff_hz))
    dt = 1.0 / SR
    a = dt / (rc + dt)
    out = [0.0] * len(buf)
    y = 0.0
    for i, x in enumerate(buf):
        y += a * (x - y)
        out[i] = y
    return out


def one_pole_hp(buf: list[float], cutoff_hz: float) -> list[float]:
    rc = 1.0 / (TWO_PI * max(20.0, cutoff_hz))
    dt = 1.0 / SR
    a = rc / (rc + dt)
    out = [0.0] * len(buf)
    y = 0.0
    x_prev = 0.0
    for i, x in enumerate(buf):
        y = a * (y + x - x_prev)
        out[i] = y
        x_prev = x
    return out


def apply_fades(buf: list[float], fade_in_ms: float = 1.5, fade_out_ms: float = 10.0) -> list[float]:
    n = len(buf)
    fi = min(n // 4, int(SR * fade_in_ms / 1000.0))
    fo = min(n // 2, int(SR * fade_out_ms / 1000.0))
    for i in range(fi):
        buf[i] *= i / max(1, fi)
    for i in range(fo):
        buf[n - 1 - i] *= i / max(1, fo)
    return buf


def write_wav_mono(path: Path, samples: list[float], target_peak: float = 0.89, fade_in_ms: float = 1.0, fade_out_ms: float = 8.0) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    buf = dc_block(samples)
    buf = apply_fades(buf, fade_in_ms, fade_out_ms)
    peak = max((abs(s) for s in buf), default=1.0)
    scale = (target_peak / peak) if peak > 1e-6 else 1.0
    pcm = bytearray(len(buf) * 2)
    for i, s in enumerate(buf):
        v = max(-1.0, min(1.0, s * scale))
        struct.pack_into("<h", pcm, i * 2, int(round(v * 32767.0)))
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(bytes(pcm))


def mix_into(dst: list[float], src: list[float], start_idx: int, gain: float = 1.0) -> None:
    n = len(dst)
    for i, v in enumerate(src):
        idx = start_idx + i
        if 0 <= idx < n:
            dst[idx] += v * gain


# ---------------------------------------------------------------------------
# Punchy Analog / MPC One-Shot Drum Synthesizers
# ---------------------------------------------------------------------------

def synth_kick(dur_s: float = 0.38, f_start: float = 165.0, f_end: float = 49.0,
               pitch_tau: float = 0.032, body_tau: float = 0.125, click_amt: float = 0.30,
               drive: float = 1.12, seed: int = 11) -> list[float]:
    rng = random.Random(seed)
    n = int(SR * dur_s)
    out = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SR
        freq = f_end + (f_start - f_end) * math.exp(-t / pitch_tau)
        ph += TWO_PI * freq / SR
        env = math.exp(-t / body_tau)
        # Clean, deep, round sub punch without square-wave clipping!
        sub = math.sin(ph) + 0.12 * math.sin(ph * 2.0) * math.exp(-t / 0.04)
        click = (math.sin(TWO_PI * 1850.0 * t) * 0.65 + (rng.uniform(-1.0, 1.0)) * 0.35) * math.exp(-t / 0.004) * click_amt
        out[i] = soft_clip(sub * env + click, drive)
    return out


def synth_808_kick(dur_s: float = 0.68, note_midi: float = 36.0, drive: float = 1.10) -> list[float]:
    f_end = midi_to_hz(note_midi)
    f_start = f_end * 3.4
    n = int(SR * dur_s)
    out = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SR
        freq = f_end + (f_start - f_end) * math.exp(-t / 0.025)
        ph += TWO_PI * freq / SR
        env = math.exp(-t / 0.26)
        # Round, clean, warm 808 sub (subtle 2nd harmonic only for small speakers, zero harsh fuzz!)
        body = math.sin(ph) + 0.14 * math.sin(ph * 2.0) * math.exp(-t / 0.14)
        punch = math.sin(TWO_PI * 1100.0 * t) * math.exp(-t / 0.003) * 0.16
        out[i] = soft_clip(body * env + punch, drive)
    return out


def synth_snare(dur_s: float = 0.30, body_hz: float = 192.0, noise_tau: float = 0.092,
                tone_amt: float = 0.62, snap_amt: float = 0.95, drive: float = 1.65, seed: int = 22) -> list[float]:
    rng = random.Random(seed)
    n = int(SR * dur_s)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    noise_hp = one_pole_hp(noise, 1100.0)
    noise_bp = one_pole_lp(noise_hp, 7800.0)
    out = [0.0] * n
    ph1 = 0.0
    ph2 = 0.0
    for i in range(n):
        t = i / SR
        f1 = body_hz * (1.0 + 0.52 * math.exp(-t / 0.014))
        f2 = body_hz * 1.66
        ph1 += TWO_PI * f1 / SR
        ph2 += TWO_PI * f2 / SR
        body = (math.sin(ph1) + 0.38 * math.sin(ph2)) * math.exp(-t / 0.052) * tone_amt
        wires = noise_bp[i] * math.exp(-t / noise_tau) * snap_amt
        crack = noise[i] * math.exp(-t / 0.006) * 0.45
        out[i] = soft_clip(body + wires + crack, drive)
    return out


def synth_clap(dur_s: float = 0.30, tail_tau: float = 0.088, seed: int = 33) -> list[float]:
    rng = random.Random(seed)
    n = int(SR * dur_s)
    raw = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    bp = one_pole_lp(one_pole_hp(raw, 950.0), 4600.0)
    taps = [0.0, 0.010, 0.021, 0.032]
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        env = 0.0
        for idx, td in enumerate(taps):
            if t >= td:
                dt = t - td
                tau = 0.011 if idx < 3 else tail_tau
                w = 0.85 if idx < 3 else 1.15
                env += w * math.exp(-dt / tau)
        out[i] = soft_clip(bp[i] * env * 0.9, 1.5)
    return out


def synth_hat(dur_s: float = 0.095, tau: float = 0.030, base_hz: float = 315.0,
              bright: float = 0.72, seed: int = 44) -> list[float]:
    rng = random.Random(seed)
    n = int(SR * dur_s)
    ratios = [1.0, 1.483, 1.805, 2.548, 2.634, 3.902]
    raw = [0.0] * n
    for i in range(n):
        t = i / SR
        metal = 0.0
        for r in ratios:
            s = math.sin(TWO_PI * base_hz * r * t)
            metal += 1.0 if s >= 0.0 else -1.0
        metal /= len(ratios)
        air = rng.uniform(-1.0, 1.0)
        raw[i] = metal * (1.0 - bright) + air * bright
    hp = one_pole_hp(raw, 5200.0)
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        env = math.exp(-t / tau)
        out[i] = soft_clip(hp[i] * env * 1.4, 1.3)
    return out


def synth_shaker(dur_s: float = 0.11, seed: int = 55) -> list[float]:
    rng = random.Random(seed)
    n = int(SR * dur_s)
    raw = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    bp = one_pole_lp(one_pole_hp(raw, 4200.0), 11000.0)
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        env = min(1.0, t / 0.014) * math.exp(-max(0.0, t - 0.010) / 0.028)
        out[i] = bp[i] * env
    return out


def synth_tom(dur_s: float = 0.30, f_start: float = 165.0, f_end: float = 92.0) -> list[float]:
    n = int(SR * dur_s)
    out = [0.0] * n
    ph = 0.0
    for i in range(n):
        t = i / SR
        f = f_end + (f_start - f_end) * math.exp(-t / 0.042)
        ph += TWO_PI * f / SR
        env = math.exp(-t / 0.11)
        out[i] = soft_clip((math.sin(ph) + 0.24 * math.sin(ph * 2.0)) * env, 1.5)
    return out


def synth_rim(dur_s: float = 0.09, seed: int = 66) -> list[float]:
    rng = random.Random(seed)
    n = int(SR * dur_s)
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        wood = math.sin(TWO_PI * 760.0 * t) * 0.7 + math.sin(TWO_PI * 1680.0 * t) * 0.5
        click = rng.uniform(-1.0, 1.0) * math.exp(-t / 0.004) * 0.4
        out[i] = soft_clip(wood * math.exp(-t / 0.016) + click, 1.6)
    return out


def synth_cowbell_perc(dur_s: float = 0.18) -> list[float]:
    n = int(SR * dur_s)
    raw = [0.0] * n
    for i in range(n):
        t = i / SR
        s1 = 1.0 if math.sin(TWO_PI * 560.0 * t) >= 0 else -1.0
        s2 = 1.0 if math.sin(TWO_PI * 845.0 * t) >= 0 else -1.0
        env = 0.65 * math.exp(-t / 0.022) + 0.35 * math.exp(-t / 0.075)
        raw[i] = (s1 + s2) * 0.5 * env
    return one_pole_lp(one_pole_hp(raw, 420.0), 2600.0)


def synth_ride(dur_s: float = 0.52, seed: int = 77) -> list[float]:
    rng = random.Random(seed)
    n = int(SR * dur_s)
    ratios = [1.0, 1.34, 1.71, 2.28, 2.91, 3.66]
    raw = [0.0] * n
    for i in range(n):
        t = i / SR
        m = sum(math.sin(TWO_PI * 520.0 * r * t) for r in ratios) / len(ratios)
        raw[i] = m * 0.62 + rng.uniform(-1.0, 1.0) * 0.38
    hp = one_pole_hp(raw, 3400.0)
    return [hp[i] * math.exp(-(i / SR) / 0.19) for i in range(n)]


# ---------------------------------------------------------------------------
# Musical Synth Chords, Bass, Clavinet, Bells & Multi-Genre Backing Loops
# ---------------------------------------------------------------------------

def synth_juno_chord(notes_midi: list[float], dur_s: float = 0.95, brightness: float = 2100.0) -> list[float]:
    """Lush detuned Juno-style analog chord stab with warm low-pass envelope."""
    n = int(SR * dur_s)
    raw = [0.0] * n
    detunes = (-0.0055, 0.0, 0.006)
    for note in notes_midi:
        base_f = midi_to_hz(note)
        for d in detunes:
            f = base_f * (1.0 + d)
            ph = 0.0
            for i in range(n):
                ph += f / SR
                if ph >= 1.0:
                    ph -= 1.0
                saw = 2.0 * ph - 1.0
                sub = math.sin(TWO_PI * ph)
                raw[i] += (saw * 0.58 + sub * 0.42)
    scale = 1.0 / (len(notes_midi) * len(detunes))
    raw = [x * scale for x in raw]
    # Swept warm low-pass filter
    out = [0.0] * n
    y = 0.0
    for i in range(n):
        t = i / SR
        cut = 420.0 + brightness * math.exp(-t / 0.24)
        rc = 1.0 / (TWO_PI * cut)
        a = (1.0 / SR) / (rc + 1.0 / SR)
        y += a * (raw[i] - y)
        env = min(1.0, t / 0.008) * math.exp(-t / 0.46)
        out[i] = soft_clip(y * env * 1.45, 1.35)
    return out


def synth_m1_organ_chord(notes_midi: list[float], dur_s: float = 0.52) -> list[float]:
    """Classic soulful Deep House FM organ/EP chord stab."""
    n = int(SR * dur_s)
    out = [0.0] * n
    inv = 1.0 / max(1, len(notes_midi))
    for note in notes_midi:
        f = midi_to_hz(note)
        for i in range(n):
            t = i / SR
            mod = math.sin(TWO_PI * f * 2.0 * t) * (1.45 * math.exp(-t / 0.07) + 0.25)
            car = math.sin(TWO_PI * f * t + mod) + 0.32 * math.sin(TWO_PI * f * 3.0 * t) * math.exp(-t / 0.09)
            env = min(1.0, t / 0.004) * math.exp(-t / 0.22)
            out[i] += car * env * inv
    return [soft_clip(x * 1.35, 1.35) for x in out]


def synth_clav_chord(notes_midi: list[float], dur_s: float = 0.26, accent: float = 1.0) -> list[float]:
    """Punchy Funk Clavinet stab with snappy auto-wah filter sweep."""
    n = int(SR * dur_s)
    raw = [0.0] * n
    inv = 1.0 / max(1, len(notes_midi))
    for note in notes_midi:
        f = midi_to_hz(note)
        ph = 0.0
        for i in range(n):
            ph += f / SR
            if ph >= 1.0:
                ph -= 1.0
            # Narrow pulse wave gives classic funky clavinet twang
            raw[i] += (1.0 if ph < 0.22 else -0.35) * inv
    out = [0.0] * n
    y = 0.0
    for i in range(n):
        t = i / SR
        cut = 480.0 + (2600.0 * accent) * math.exp(-t / 0.055)
        rc = 1.0 / (TWO_PI * cut)
        a = (1.0 / SR) / (rc + 1.0 / SR)
        y += a * (raw[i] - y)
        env = min(1.0, t / 0.003) * math.exp(-t / 0.115)
        out[i] = soft_clip(y * env * 1.7, 1.5)
    return out


def synth_analog_bass(note_midi: float, dur_s: float = 0.45, pluck: float = 1.0) -> list[float]:
    """Fat Moog/SH-101 analog bass note."""
    n = int(SR * dur_s)
    f = midi_to_hz(note_midi)
    raw = [0.0] * n
    ph = 0.0
    for i in range(n):
        ph += f / SR
        if ph >= 1.0:
            ph -= 1.0
        saw = 2.0 * ph - 1.0
        sub = math.sin(TWO_PI * ph)
        raw[i] = sub * 0.62 + saw * 0.38
    out = [0.0] * n
    y = 0.0
    for i in range(n):
        t = i / SR
        cut = 160.0 + 1150.0 * pluck * math.exp(-t / 0.085)
        rc = 1.0 / (TWO_PI * cut)
        a = (1.0 / SR) / (rc + 1.0 / SR)
        y += a * (raw[i] - y)
        env = min(1.0, t / 0.004) * math.exp(-t / (dur_s * 0.58))
        out[i] = soft_clip(y * env * 1.65, 1.45)
    return out


def synth_bell_note(note_midi: float, dur_s: float = 0.72) -> list[float]:
    """Glassy dark Trap FM bell."""
    n = int(SR * dur_s)
    f = midi_to_hz(note_midi)
    out = [0.0] * n
    for i in range(n):
        t = i / SR
        mod = math.sin(TWO_PI * f * 3.0 * t) * 1.15 * math.exp(-t / 0.09)
        tone = math.sin(TWO_PI * f * t + mod) + 0.25 * math.sin(TWO_PI * f * 2.0 * t) * math.exp(-t / 0.18)
        env = min(1.0, t / 0.003) * math.exp(-t / 0.28)
        out[i] = tone * env
    return out


def synth_arp_pluck(note_midi: float, dur_s: float = 0.20) -> list[float]:
    """80s Synthwave rolling 16th-note saw/pulse pluck."""
    n = int(SR * dur_s)
    f = midi_to_hz(note_midi)
    raw = [0.0] * n
    ph1 = 0.0
    ph2 = 0.0
    for i in range(n):
        ph1 += f / SR
        ph2 += (f * 1.005) / SR
        if ph1 >= 1.0:
            ph1 -= 1.0
        if ph2 >= 1.0:
            ph2 -= 1.0
        raw[i] = 0.5 * ((2.0 * ph1 - 1.0) + (2.0 * ph2 - 1.0))
    out = [0.0] * n
    y = 0.0
    for i in range(n):
        t = i / SR
        cut = 420.0 + 2500.0 * math.exp(-t / 0.045)
        rc = 1.0 / (TWO_PI * cut)
        a = (1.0 / SR) / (rc + 1.0 / SR)
        y += a * (raw[i] - y)
        env = min(1.0, t / 0.003) * math.exp(-t / 0.085)
        out[i] = y * env
    return out


# ---------------------------------------------------------------------------
# Multi-Genre 2-Bar Musical Backing Loops
# ---------------------------------------------------------------------------

def make_bg_house_120() -> list[float]:
    """120 BPM 2-bar Soulful Deep House organ chords + pumping sub + gentle shaker."""
    bpm = 120.0
    spb = 60.0 / bpm
    n = int(round(8.0 * spb * SR))
    buf = [0.0] * n
    shk = synth_shaker(0.085, seed=101)

    # Am9 -> Fmaj7 -> Dm9 -> Em7
    chords = [
        (0.0, [57, 60, 64, 67, 71], 0.55),
        (0.75, [57, 60, 64, 67, 71], 0.42),
        (1.5, [57, 60, 64, 67, 71], 0.48),
        (2.5, [53, 57, 60, 64, 69], 0.55),
        (3.5, [53, 57, 60, 64, 69], 0.42),
        (4.0, [50, 53, 57, 60, 64], 0.58),
        (4.75, [50, 53, 57, 60, 64], 0.42),
        (5.5, [50, 53, 57, 60, 64], 0.48),
        (6.5, [52, 55, 59, 62, 67], 0.58),
        (7.5, [52, 55, 59, 62, 67], 0.42),
    ]
    for b, notes, g in chords:
        mix_into(buf, synth_m1_organ_chord(notes, 0.46), int(b * spb * SR), g)

    # Pumping deep house octave bass
    bass_pat = [
        (0.0, 45, 0.52), (0.75, 45, 0.40), (1.5, 48, 0.42), (2.0, 41, 0.52), (3.0, 41, 0.44), (3.5, 43, 0.38),
        (4.0, 38, 0.54), (4.75, 38, 0.40), (5.5, 41, 0.42), (6.0, 40, 0.52), (7.0, 40, 0.44), (7.5, 43, 0.40),
    ]
    for b, note, g in bass_pat:
        mix_into(buf, synth_analog_bass(note, 0.34, pluck=0.8), int(b * spb * SR), g)

    # Subtle offbeat shaker pulse
    for i in range(8):
        mix_into(buf, shk, int((i + 0.5) * spb * SR), 0.16)

    return [soft_clip(x * 0.9, 1.35) for x in buf]


def make_bg_funk_102() -> list[float]:
    """102 BPM 2-bar Electro-Funk Clavinet comping + bouncy slap bass."""
    bpm = 102.0
    spb = 60.0 / bpm
    n = int(round(8.0 * spb * SR))
    buf = [0.0] * n

    # Em7 -> A9 -> Em7 -> Cmaj7 / B7
    stabs = [
        (0.0, [52, 55, 59, 62, 66], 0.60, 1.0),
        (0.75, [52, 55, 59, 62, 66], 0.42, 0.7),
        (1.5, [52, 55, 59, 62, 66], 0.52, 0.9),
        (2.25, [57, 61, 64, 67, 71], 0.55, 1.0),
        (3.25, [57, 61, 64, 67, 71], 0.46, 0.8),
        (4.0, [52, 55, 59, 62, 66], 0.60, 1.0),
        (4.75, [52, 55, 59, 62, 66], 0.42, 0.7),
        (5.5, [52, 55, 59, 62, 66], 0.52, 0.9),
        (6.0, [48, 52, 55, 59, 64], 0.56, 1.0),
        (7.0, [47, 51, 54, 57, 62], 0.56, 1.0),
        (7.5, [47, 51, 54, 57, 62], 0.44, 0.8),
    ]
    for b, notes, g, acc in stabs:
        mix_into(buf, synth_clav_chord(notes, 0.26, acc), int(b * spb * SR), g)

    # Groovy syncopated funk bassline
    bass = [
        (0.0, 40, 0.62, 1.2), (0.75, 52, 0.48, 1.4), (1.25, 43, 0.45, 1.0), (1.75, 45, 0.52, 1.1),
        (2.25, 45, 0.58, 1.2), (3.0, 57, 0.45, 1.4), (3.5, 43, 0.48, 1.0),
        (4.0, 40, 0.62, 1.2), (4.75, 52, 0.48, 1.4), (5.5, 43, 0.48, 1.1),
        (6.0, 48, 0.58, 1.2), (6.75, 47, 0.52, 1.1), (7.5, 50, 0.48, 1.3),
    ]
    for b, note, g, plk in bass:
        mix_into(buf, synth_analog_bass(note, 0.30, pluck=plk), int(b * spb * SR), g)

    return [soft_clip(x * 0.9, 1.4) for x in buf]


def make_bg_trap_136(key_shift: int = 0) -> list[float]:
    """136 BPM (or 140 BPM) 2-bar dark modern Trap bell melody + atmospheric minor pad."""
    bpm = 136.0 if key_shift == 0 else 140.0
    spb = 60.0 / bpm
    n = int(round(8.0 * spb * SR))
    buf = [0.0] * n

    # Dark minor pad (D minor for Cart 1; F minor when key_shift=+3)
    pad1 = synth_juno_chord([50 + key_shift, 53 + key_shift, 57 + key_shift, 60 + key_shift], 1.75, brightness=750.0)
    pad2 = synth_juno_chord([46 + key_shift, 50 + key_shift, 53 + key_shift, 57 + key_shift], 1.75, brightness=750.0)
    mix_into(buf, pad1, 0, 0.45)
    mix_into(buf, pad2, int(4.0 * spb * SR), 0.45)

    # Haunting FM bell arpeggio with subtle echo
    melody = [
        (0.0, 74), (0.5, 77), (1.0, 81), (1.5, 77), (2.0, 74), (2.5, 76), (3.0, 72), (3.5, 74),
        (4.0, 70), (4.5, 74), (5.0, 77), (5.5, 74), (6.0, 72), (6.5, 76), (7.0, 74), (7.5, 69),
    ]
    for b, note in melody:
        bell = synth_bell_note(note + key_shift, 0.55)
        mix_into(buf, bell, int(b * spb * SR), 0.36)
        mix_into(buf, bell, int((b + 0.375) * spb * SR), 0.14)

    return [soft_clip(x * 0.95, 1.3) for x in buf]


def make_bg_french_house_122() -> list[float]:
    """122 BPM 2-bar French House filtered disco synth chords + funky octave bass."""
    bpm = 122.0
    spb = 60.0 / bpm
    n = int(round(8.0 * spb * SR))
    buf = [0.0] * n
    shk = synth_shaker(0.08, seed=202)

    # Fm9 -> Dbmaj7 -> Eb6 -> Cm7
    chords = [
        (0.0, [53, 56, 60, 63, 67], 0.56),
        (1.5, [53, 56, 60, 63, 67], 0.44),
        (2.0, [49, 53, 56, 60, 63], 0.56),
        (3.5, [49, 53, 56, 60, 63], 0.44),
        (4.0, [51, 55, 58, 60, 63], 0.56),
        (5.5, [51, 55, 58, 60, 63], 0.44),
        (6.0, [48, 51, 55, 58, 62], 0.56),
        (7.5, [48, 51, 55, 58, 62], 0.44),
    ]
    for b, notes, g in chords:
        mix_into(buf, synth_juno_chord(notes, 0.62, brightness=2400.0), int(b * spb * SR), g)

    # Disco octave pumping bass
    bass = [
        (0.0, 41, 0.52), (0.5, 53, 0.40), (1.0, 41, 0.48), (1.5, 53, 0.42),
        (2.0, 37, 0.52), (2.5, 49, 0.40), (3.0, 37, 0.48), (3.5, 49, 0.42),
        (4.0, 39, 0.52), (4.5, 51, 0.40), (5.0, 39, 0.48), (5.5, 51, 0.42),
        (6.0, 36, 0.54), (6.5, 48, 0.40), (7.0, 39, 0.46), (7.5, 43, 0.42),
    ]
    for b, note, g in bass:
        mix_into(buf, synth_analog_bass(note, 0.24, pluck=1.1), int(b * spb * SR), g)

    for i in range(8):
        mix_into(buf, shk, int((i + 0.5) * spb * SR), 0.16)

    # French-house rhythmic sidechain duck on every quarter-note beat!
    for i in range(n):
        beat_frac = ((i / SR) / spb) % 1.0
        duck = 0.42 + 0.58 * min(1.0, beat_frac / 0.28)
        buf[i] = soft_clip(buf[i] * duck, 1.35)
    return buf


def make_bg_synthwave_110() -> list[float]:
    """110 BPM 2-bar 80s Outrun rolling 16th-note Juno arpeggio + driving retro bass."""
    bpm = 110.0
    spb = 60.0 / bpm
    n = int(round(8.0 * spb * SR))
    buf = [0.0] * n

    # Warm pad bed (Fm -> Db -> Eb -> Cm)
    mix_into(buf, synth_juno_chord([53, 56, 60], 1.15, brightness=1100.0), 0, 0.34)
    mix_into(buf, synth_juno_chord([49, 53, 56], 1.15, brightness=1100.0), int(2.0 * spb * SR), 0.34)
    mix_into(buf, synth_juno_chord([51, 55, 58], 1.15, brightness=1100.0), int(4.0 * spb * SR), 0.34)
    mix_into(buf, synth_juno_chord([48, 51, 55], 1.15, brightness=1100.0), int(6.0 * spb * SR), 0.34)

    # Rolling 16th-note Outrun arpeggio
    arp_groups = [
        [65, 68, 72, 68],  # Fm
        [61, 65, 68, 65],  # Db
        [63, 67, 70, 67],  # Eb
        [60, 63, 67, 70],  # Cm7
    ]
    for s in range(32):
        grp = arp_groups[s // 8]
        note = grp[s % 4]
        mix_into(buf, synth_arp_pluck(note, 0.16), int(s * 0.25 * spb * SR), 0.34)

    # Driving 8th-note retro bass
    roots = [41, 37, 39, 36]
    for e in range(16):
        r = roots[e // 4]
        mix_into(buf, synth_analog_bass(r, 0.24, pluck=1.25), int(e * 0.5 * spb * SR), 0.50)

    return [soft_clip(x * 0.9, 1.35) for x in buf]


def make_bg_garage_130() -> list[float]:
    """130 BPM 2-bar UK Garage 2-step bouncy organ stabs + warm sub."""
    bpm = 130.0
    spb = 60.0 / bpm
    n = int(round(8.0 * spb * SR))
    buf = [0.0] * n

    stabs = [
        (0.0, [53, 56, 60, 63, 67], 0.55),
        (0.75, [53, 56, 60, 63, 67], 0.44),
        (2.0, [49, 53, 56, 60, 63], 0.55),
        (2.75, [49, 53, 56, 60, 63], 0.44),
        (4.0, [51, 55, 58, 60, 63], 0.55),
        (4.75, [51, 55, 58, 60, 63], 0.44),
        (5.5, [51, 55, 58, 60, 63], 0.42),
        (6.5, [48, 51, 55, 58, 62], 0.55),
        (7.5, [48, 51, 55, 58, 62], 0.46),
    ]
    for b, notes, g in stabs:
        mix_into(buf, synth_m1_organ_chord(notes, 0.34), int(b * spb * SR), g)

    bass = [
        (0.0, 41, 0.58), (1.5, 41, 0.46), (2.25, 37, 0.55), (3.5, 39, 0.48),
        (4.0, 39, 0.58), (5.5, 43, 0.48), (6.5, 36, 0.56), (7.25, 39, 0.46),
    ]
    for b, note, g in bass:
        mix_into(buf, synth_analog_bass(note, 0.36, pluck=0.95), int(b * spb * SR), g)

    return [soft_clip(x * 0.9, 1.4) for x in buf]


# ---------------------------------------------------------------------------
# Note/Backing Event Helpers
# ---------------------------------------------------------------------------

def sort_events(evts: list[dict]) -> list[dict]:
    return sorted(evts, key=lambda e: (float(e["beat"]), int(e.get("pad", e.get("slot", 0)))))


def ev_pad(beat: float, pad: int, vel: int = 112) -> dict:
    return {"beat": round(beat, 3), "pad": pad, "vel": vel}


def ev_bg(beat: float, slot: int, vel: int = 96) -> dict:
    return {"beat": round(beat, 3), "slot": slot, "vel": vel}


def neosoul_backing_4bar(include_hats: bool = False) -> list[dict]:
    """Warm Neo-Soul Dm9 -> G13 -> Cmaj9 -> A7 4-bar chord & bass backing."""
    evts = []
    chords = [(0.0, 12, 16), (4.0, 13, 17), (8.0, 14, 18), (12.0, 15, 19)]
    for b0, ch, bs in chords:
        evts.append(ev_bg(b0, ch, 84))
        evts.append(ev_bg(b0, bs, 96))
        evts.append(ev_bg(b0 + 2.5, ch, 70))
        evts.append(ev_bg(b0 + 2.5, bs, 82))
        if include_hats:
            for h in range(8):
                evts.append(ev_bg(b0 + h * 0.5, 2, 54 if h % 2 == 0 else 38))
    return sort_events(evts)


# ---------------------------------------------------------------------------
# 1. Upgrade Cartridge 01 (01-day-one-beats)
# ---------------------------------------------------------------------------

def upgrade_cartridge_01() -> None:
    cdir = ROOT / "cartridges/01-day-one-beats"
    kdir = cdir / "kits"

    print("Synthesizing punchier core drums + 3 new genre backing loops for 01-day-one-beats...")
    write_wav_mono(kdir / "kick.wav", synth_kick(0.36, 168.0, 49.0, 0.030, 0.120, 0.32, 1.12, seed=101), target_peak=0.82)
    write_wav_mono(kdir / "snare.wav", synth_snare(0.28, 196.0, 0.088, 0.64, 0.98, 1.45, seed=102), target_peak=0.84)
    write_wav_mono(kdir / "hat_closed.wav", synth_hat(0.085, 0.028, 325.0, 0.72, seed=103), target_peak=0.82)
    write_wav_mono(kdir / "hat_open.wav", synth_hat(0.34, 0.145, 325.0, 0.74, seed=104), target_peak=0.80)
    write_wav_mono(kdir / "kick_808.wav", synth_808_kick(0.66, 38.0, 1.10), target_peak=0.80)  # D1
    write_wav_mono(kdir / "clap.wav", synth_clap(0.28, 0.084, seed=105), target_peak=0.84)

    # 3 new lush 2-bar backing loops (slots 21, 22, 23)
    write_wav_mono(kdir / "bg_house_120.wav", make_bg_house_120(), target_peak=0.86, fade_in_ms=2.0, fade_out_ms=12.0)
    write_wav_mono(kdir / "bg_funk_102.wav", make_bg_funk_102(), target_peak=0.86, fade_in_ms=2.0, fade_out_ms=12.0)
    write_wav_mono(kdir / "bg_trap_136.wav", make_bg_trap_136(0), target_peak=0.86, fade_in_ms=2.0, fade_out_ms=12.0)

    cpath = cdir / "cartridge.json"
    data = json.loads(cpath.read_text(encoding="utf-8"))
    data["version"] = "0.6.0"

    # Keep existing backing_kit 16..20, add 21, 22, 23
    bkit = [b for b in data.get("backing_kit", []) if b["slot"] <= 20]
    bkit.extend([
        {
            "slot": 21,
            "name": "HOUSE LOOP",
            "sample": "kits/bg_house_120.wav",
            "gain": 0.95,
            "pan": 0.0,
            "choke_group": 4,
            "synth_fallback": "chord1",
        },
        {
            "slot": 22,
            "name": "FUNK LOOP",
            "sample": "kits/bg_funk_102.wav",
            "gain": 0.95,
            "pan": 0.0,
            "choke_group": 4,
            "synth_fallback": "chord2",
        },
        {
            "slot": 23,
            "name": "TRAP LOOP",
            "sample": "kits/bg_trap_136.wav",
            "gain": 0.95,
            "pan": 0.0,
            "choke_group": 4,
            "synth_fallback": "chord1",
        },
    ])
    data["backing_kit"] = bkit

    # Build Melodics/Kayel-inspired musical Beat Highway grooves (all with Bar-4 turnarounds!)
    # 1. hw-01-first-pulse: HOUSE PULSE (2 PADS) over Deep House 120 BPM
    hw1_notes = []
    for bar in range(4):
        b = bar * 4.0
        hw1_notes.extend([ev_pad(b + 0.0, 0, 120), ev_pad(b + 1.0, 1, 112), ev_pad(b + 2.0, 0, 118), ev_pad(b + 3.0, 1, 114)])
        if bar == 3:
            hw1_notes.append(ev_pad(b + 3.5, 0, 110))  # Bar-4 turnaround pickup!
    hw1_bg = [ev_bg(0.0, 21, 108), ev_bg(8.0, 21, 108)]

    # 2. hw-02-double-kick: NEO-SOUL BOUNCE (2 PADS) over warm Rhodes + subtle hats
    hw2_notes = []
    for bar in range(4):
        b = bar * 4.0
        hw2_notes.extend([
            ev_pad(b + 0.0, 0, 120),
            ev_pad(b + 1.0, 1, 114),
            ev_pad(b + 2.0, 0, 110),
            ev_pad(b + 2.5, 0, 116),
            ev_pad(b + 3.0, 1, 115),
        ])
        if bar == 3:
            hw2_notes.append(ev_pad(b + 3.5, 1, 98))  # Bar-4 ghost snare turnaround
    hw2_bg = neosoul_backing_4bar(include_hats=True)

    # 3. hw-03-meet-hihat: 2-HAND HATS (3 PADS) - classic Melodics steady 8th hats + Kick/Snare
    hw3_notes = []
    for bar in range(4):
        b = bar * 4.0
        for h in range(8):
            hw3_notes.append(ev_pad(b + h * 0.5, 2, 96 if h % 2 == 0 else 76))
        hw3_notes.extend([ev_pad(b + 0.0, 0, 120), ev_pad(b + 1.0, 1, 116), ev_pad(b + 2.0, 0, 114), ev_pad(b + 3.0, 1, 116)])
        if bar == 3:
            hw3_notes.append(ev_pad(b + 2.5, 0, 112))  # Bar-4 kick bounce!
    hw3_bg = neosoul_backing_4bar(include_hats=False)

    # 4. hw-04-essential-groove: FUNK POCKET (3 PADS) over Clavinet + Slap Bass (102 BPM)
    hw4_notes = []
    for bar in range(4):
        b = bar * 4.0
        for h in range(8):
            hw4_notes.append(ev_pad(b + h * 0.5, 2, 98 if h % 2 == 0 else 78))
        hw4_notes.extend([
            ev_pad(b + 0.0, 0, 120),
            ev_pad(b + 1.0, 1, 116),
            ev_pad(b + 1.75, 0, 108),
            ev_pad(b + 2.5, 0, 116),
            ev_pad(b + 3.0, 1, 118),
        ])
        if bar == 3:
            hw4_notes.append(ev_pad(b + 3.5, 1, 104))
    hw4_bg = [ev_bg(0.0, 22, 110), ev_bg(8.0, 22, 110)]

    # 5. hw-05-house-groove: CLUB 4x4 LIFT (4 PADS) over Deep House 120 BPM
    hw5_notes = []
    for bar in range(4):
        b = bar * 4.0
        for q in range(4):
            hw5_notes.append(ev_pad(b + q * 1.0, 0, 122))  # 4-on-the-floor Kick
            hw5_notes.append(ev_pad(b + q * 1.0 + 0.5, 3, 94))  # Offbeat Open Hat!
        hw5_notes.extend([ev_pad(b + 1.0, 5, 116), ev_pad(b + 3.0, 5, 118)])  # P6 Clap on 2 & 4
        if bar == 3:
            hw5_notes.extend([ev_pad(b + 3.5, 1, 108), ev_pad(b + 3.75, 1, 114)])  # Club fill
    hw5_bg = [ev_bg(0.0, 21, 108), ev_bg(8.0, 21, 108)]

    # 6. hw-06-boom-bap: 808 TRAP BOUNCE (4 PADS) over Dark Trap 136 BPM half-time
    hw6_notes = []
    for bar in range(4):
        b = bar * 4.0
        # Crisp 8th hats + Bar-4 double-time trap roll!
        for h in range(8):
            hw6_notes.append(ev_pad(b + h * 0.5, 2, 92 if h % 2 == 0 else 74))
        if bar == 3:
            hw6_notes.extend([ev_pad(b + 3.25, 2, 86), ev_pad(b + 3.75, 2, 90)])
        # Half-time Trap: 808 (P5=pad 4) on 1, 1.5, 2.5 + Clap (P6=pad 5) on beat 3!
        hw6_notes.extend([
            ev_pad(b + 0.0, 4, 124),
            ev_pad(b + 1.5, 4, 112),
            ev_pad(b + 2.0, 5, 120),
        ])
        if bar % 2 == 1:
            hw6_notes.append(ev_pad(b + 3.5, 4, 116))
        else:
            hw6_notes.append(ev_pad(b + 3.0, 3, 88))  # Open hat accent
    hw6_bg = [ev_bg(0.0, 23, 112), ev_bg(8.0, 23, 112)]

    # 7. hw-07-liquid-dnb: LIQUID DNB BREAK (4 PADS) 164 BPM with Bar-4 Amen turnaround
    hw7_notes = []
    for bar in range(4):
        b = bar * 4.0
        for h in range(4):
            hw7_notes.append(ev_pad(b + h * 1.0, 2, 92))
        hw7_notes.extend([
            ev_pad(b + 0.0, 0, 122),
            ev_pad(b + 1.0, 1, 118),
            ev_pad(b + 2.5, 0, 118),
            ev_pad(b + 3.0, 1, 120),
        ])
        if bar == 3:
            hw7_notes.extend([ev_pad(b + 3.5, 3, 94), ev_pad(b + 3.75, 1, 108)])
        else:
            hw7_notes.append(ev_pad(b + 1.5, 3, 86))
    hw7_bg = neosoul_backing_4bar(include_hats=False)

    hw_updates = {
        "hw-01-first-pulse": {
            "title": "HOUSE PULSE (2 PADS)",
            "subtitle": "2-pad Kick & Snare over soulful House chords",
            "tip": "Start fun! Just P1 Kick & P2 Snare over Deep House. Watch Bar 4!",
            "tier": 1,
            "bpm": 120,
            "notes": sort_events(hw1_notes),
            "backing": hw1_bg,
        },
        "hw-02-double-kick": {
            "title": "NEO-SOUL BOUNCE (2 PADS)",
            "subtitle": "2-pad double-kick pocket + warm Rhodes loop",
            "tip": "Double kick on 2 & 2.5 gives instant hip-hop bounce! LOOP repeats 2 bars.",
            "tier": 1,
            "bpm": 88,
            "notes": sort_events(hw2_notes),
            "backing": hw2_bg,
        },
        "hw-03-meet-hihat": {
            "title": "2-HAND HATS (3 PADS)",
            "subtitle": "Steady 8th hats (right hand) + Kick/Snare",
            "tip": "Melodics classic: lock steady 8th hats on P3 while left hand grooves!",
            "tier": 2,
            "bpm": 92,
            "notes": sort_events(hw3_notes),
            "backing": hw3_bg,
        },
        "hw-04-essential-groove": {
            "title": "FUNK POCKET (3 PADS)",
            "subtitle": "Syncopated Funk drums over Clav & Slap Bass",
            "tip": "Lock your P1 kick with the funky slap bass! Press LOOP to drill Bar 3-4.",
            "tier": 2,
            "bpm": 102,
            "notes": sort_events(hw4_notes),
            "backing": hw4_bg,
        },
        "hw-05-house-groove": {
            "title": "CLUB 4x4 LIFT (4 PADS)",
            "subtitle": "4-on-floor Kick, P6 Clap & offbeat Open Hat",
            "tip": "Drive P1 Kick every beat, P6 Clap on 2 & 4, and P4 Open Hat on the 'and'!",
            "tier": 3,
            "bpm": 120,
            "notes": sort_events(hw5_notes),
            "backing": hw5_bg,
        },
        "hw-06-boom-bap": {
            "title": "808 TRAP BOUNCE (4 PADS)",
            "subtitle": "Half-time 808 Sub, P6 Clap & Bar-4 hat roll",
            "tip": "Half-time feel: P6 Clap hits beat 3! Hit P5 808 hard & ride P3 hats.",
            "tier": 3,
            "bpm": 136,
            "notes": sort_events(hw6_notes),
            "backing": hw6_bg,
        },
        "hw-07-liquid-dnb": {
            "title": "LIQUID DNB BREAK (4 PADS)",
            "subtitle": "Fast 2-step Drum & Bass + Bar-4 Amen fill",
            "tip": "Kick on 1 & 2.5, Snare on 2 & 4, crisp hats! Use Wheel for 60%/80% speed.",
            "tier": 4,
            "bpm": 164,
            "notes": sort_events(hw7_notes),
            "backing": hw7_bg,
        },
    }

    # Distinct, groovy 2-bar backing tracks for all 3 Shortcut Dojo decks!
    dojo1_bg = sort_events([
        ev_bg(0.0, 22, 108),  # Funk loop (102 BPM)
        ev_bg(0.0, 0, 96), ev_bg(1.0, 1, 90), ev_bg(1.75, 0, 84), ev_bg(2.5, 0, 92), ev_bg(3.0, 1, 92),
        ev_bg(4.0, 0, 96), ev_bg(5.0, 1, 90), ev_bg(5.75, 0, 84), ev_bg(6.5, 0, 92), ev_bg(7.0, 1, 92),
    ] + [ev_bg(h * 0.5, 2, 66 if h % 2 == 0 else 48) for h in range(16)])

    dojo2_bg = sort_events([
        ev_bg(0.0, 20, 104),  # Dusty Rhodes loop (88-90 BPM)
        ev_bg(0.0, 0, 98), ev_bg(1.0, 1, 94), ev_bg(2.0, 0, 88), ev_bg(2.5, 0, 96), ev_bg(3.0, 1, 94),
        ev_bg(4.0, 0, 98), ev_bg(5.0, 1, 94), ev_bg(5.75, 0, 86), ev_bg(6.5, 0, 94), ev_bg(7.0, 1, 94),
    ] + [ev_bg(h * 0.5, 2, 62 if h % 2 == 0 else 46) for h in range(16)])

    dojo3_bg = sort_events([
        ev_bg(0.0, 21, 108),  # Deep House loop (120 BPM)
        ev_bg(0.0, 0, 100), ev_bg(1.0, 0, 96), ev_bg(1.0, 5, 92), ev_bg(2.0, 0, 98), ev_bg(3.0, 0, 96), ev_bg(3.0, 5, 94),
        ev_bg(4.0, 0, 100), ev_bg(5.0, 0, 96), ev_bg(5.0, 5, 92), ev_bg(6.0, 0, 98), ev_bg(7.0, 0, 96), ev_bg(7.0, 5, 94),
    ] + [ev_bg(i + 0.5, 3, 66) for i in range(8)])

    dojo_updates = {
        "dojo-01-essentials": {"bpm": 102, "backing": dojo1_bg},
        "dojo-02-pocket-chops": {"bpm": 90, "backing": dojo2_bg},
        "dojo-03-pro-14x": {"bpm": 120, "backing": dojo3_bg},
    }

    for l in data["lessons"]:
        lid = l["id"]
        if lid in hw_updates:
            l.update(hw_updates[lid])
        elif lid in dojo_updates:
            l.update(dojo_updates[lid])

    cpath.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    print(f"Updated {cpath}")


# ---------------------------------------------------------------------------
# 2. Build Brand-New Cartridge 03: MODERN GROOVES & SYNTHS
# ---------------------------------------------------------------------------

def build_cartridge_03() -> None:
    cdir = ROOT / "cartridges/03-modern-grooves"
    kdir = cdir / "kits"
    kdir.mkdir(parents=True, exist_ok=True)

    print("Synthesizing 909/Synthwave/Garage/Trap kit + 4 backing loops for 03-modern-grooves...")
    write_wav_mono(kdir / "kick_909.wav", synth_kick(0.34, 195.0, 52.0, 0.024, 0.120, 0.36, 1.15, seed=301), target_peak=0.82)
    write_wav_mono(kdir / "snare_909.wav", synth_snare(0.28, 218.0, 0.095, 0.58, 1.05, 1.45, seed=302), target_peak=0.84)
    write_wav_mono(kdir / "hat_909_cl.wav", synth_hat(0.075, 0.024, 380.0, 0.78, seed=303), target_peak=0.82)
    write_wav_mono(kdir / "hat_909_op.wav", synth_hat(0.36, 0.155, 380.0, 0.80, seed=304), target_peak=0.80)
    write_wav_mono(kdir / "sub_808_f.wav", synth_808_kick(0.70, 41.0, 1.10), target_peak=0.80)  # F1
    write_wav_mono(kdir / "clap_trap.wav", synth_clap(0.27, 0.082, seed=305), target_peak=0.84)
    write_wav_mono(kdir / "shaker.wav", synth_shaker(0.10, seed=306))
    write_wav_mono(kdir / "ride_909.wav", synth_ride(0.48, seed=307))
    write_wav_mono(kdir / "tom_909_lo.wav", synth_tom(0.28, 155.0, 82.0))
    write_wav_mono(kdir / "clave_rim.wav", synth_rim(0.085, seed=308))
    write_wav_mono(kdir / "tom_909_hi.wav", synth_tom(0.24, 235.0, 138.0))
    write_wav_mono(kdir / "cowbell.wav", synth_cowbell_perc(0.18))

    # Juno/Analog Synth Chords in F minor: Fm9, Dbmaj7, Eb6, Cm7
    write_wav_mono(kdir / "synth_fm9.wav", synth_juno_chord([53, 56, 60, 63, 67], 0.92, 2300.0))
    write_wav_mono(kdir / "synth_dbmaj7.wav", synth_juno_chord([49, 53, 56, 60, 63], 0.92, 2300.0))
    write_wav_mono(kdir / "synth_eb6.wav", synth_juno_chord([51, 55, 58, 60, 63], 0.92, 2300.0))
    write_wav_mono(kdir / "synth_cm7.wav", synth_juno_chord([48, 51, 55, 58, 62], 0.92, 2300.0))

    # Backing kit: Fat Moog basses (16..19) + 4 multi-genre 2-bar loops (20..23)
    write_wav_mono(kdir / "bass_f.wav", synth_analog_bass(41, 0.55, 1.15))
    write_wav_mono(kdir / "bass_db.wav", synth_analog_bass(37, 0.55, 1.15))
    write_wav_mono(kdir / "bass_eb.wav", synth_analog_bass(39, 0.55, 1.15))
    write_wav_mono(kdir / "bass_c.wav", synth_analog_bass(36, 0.55, 1.15))
    write_wav_mono(kdir / "bg_french_house_122.wav", make_bg_french_house_122(), 0.86, 2.0, 12.0)
    write_wav_mono(kdir / "bg_synthwave_110.wav", make_bg_synthwave_110(), 0.86, 2.0, 12.0)
    write_wav_mono(kdir / "bg_garage_130.wav", make_bg_garage_130(), 0.86, 2.0, 12.0)
    write_wav_mono(kdir / "bg_trap_fm_140.wav", make_bg_trap_136(key_shift=3), 0.86, 2.0, 12.0)

    kit = [
        {"pad": 0, "name": "909 KICK", "sample": "kits/kick_909.wav", "gain": 1.16, "pan": 0.0, "choke_group": -1, "synth_fallback": "kick"},
        {"pad": 1, "name": "909 SNR", "sample": "kits/snare_909.wav", "gain": 1.12, "pan": 0.0, "choke_group": -1, "synth_fallback": "snare"},
        {"pad": 2, "name": "909 HAT", "sample": "kits/hat_909_cl.wav", "gain": 0.88, "pan": 0.16, "choke_group": 1, "synth_fallback": "closed_hat"},
        {"pad": 3, "name": "OPEN HT", "sample": "kits/hat_909_op.wav", "gain": 0.68, "pan": 0.22, "choke_group": 1, "synth_fallback": "open_hat"},
        {"pad": 4, "name": "808 SUB", "sample": "kits/sub_808_f.wav", "gain": 1.15, "pan": 0.0, "choke_group": -1, "synth_fallback": "kick"},
        {"pad": 5, "name": "TRP CLP", "sample": "kits/clap_trap.wav", "gain": 1.08, "pan": 0.06, "choke_group": -1, "synth_fallback": "clap"},
        {"pad": 6, "name": "SHAKER", "sample": "kits/shaker.wav", "gain": 0.84, "pan": -0.18, "choke_group": 1, "synth_fallback": "closed_hat"},
        {"pad": 7, "name": "RIDE", "sample": "kits/ride_909.wav", "gain": 0.80, "pan": 0.26, "choke_group": -1, "synth_fallback": "ride"},
        {"pad": 8, "name": "LO TOM", "sample": "kits/tom_909_lo.wav", "gain": 0.96, "pan": -0.22, "choke_group": -1, "synth_fallback": "tom_low"},
        {"pad": 9, "name": "CLAVE", "sample": "kits/clave_rim.wav", "gain": 0.94, "pan": -0.14, "choke_group": -1, "synth_fallback": "rim"},
        {"pad": 10, "name": "HI TOM", "sample": "kits/tom_909_hi.wav", "gain": 0.96, "pan": 0.22, "choke_group": -1, "synth_fallback": "tom_high"},
        {"pad": 11, "name": "COWBELL", "sample": "kits/cowbell.wav", "gain": 0.90, "pan": -0.20, "choke_group": -1, "synth_fallback": "perc"},
        {"pad": 12, "name": "Fm9", "sample": "kits/synth_fm9.wav", "gain": 0.92, "pan": -0.10, "choke_group": 2, "synth_fallback": "chord1"},
        {"pad": 13, "name": "Dbmaj7", "sample": "kits/synth_dbmaj7.wav", "gain": 0.92, "pan": 0.10, "choke_group": 2, "synth_fallback": "chord2"},
        {"pad": 14, "name": "Eb6", "sample": "kits/synth_eb6.wav", "gain": 0.92, "pan": -0.10, "choke_group": 2, "synth_fallback": "chord1"},
        {"pad": 15, "name": "Cm7", "sample": "kits/synth_cm7.wav", "gain": 0.92, "pan": 0.10, "choke_group": 2, "synth_fallback": "chord2"},
    ]

    backing_kit = [
        {"slot": 16, "name": "BASS F", "sample": "kits/bass_f.wav", "gain": 0.95, "pan": 0.0, "choke_group": 3, "synth_fallback": "bass"},
        {"slot": 17, "name": "BASS Db", "sample": "kits/bass_db.wav", "gain": 0.95, "pan": 0.0, "choke_group": 3, "synth_fallback": "bass"},
        {"slot": 18, "name": "BASS Eb", "sample": "kits/bass_eb.wav", "gain": 0.95, "pan": 0.0, "choke_group": 3, "synth_fallback": "bass"},
        {"slot": 19, "name": "BASS C", "sample": "kits/bass_c.wav", "gain": 0.95, "pan": 0.0, "choke_group": 3, "synth_fallback": "bass"},
        {"slot": 20, "name": "FRENCH HSE", "sample": "kits/bg_french_house_122.wav", "gain": 0.95, "pan": 0.0, "choke_group": 4, "synth_fallback": "chord1"},
        {"slot": 21, "name": "SYNTHWAVE", "sample": "kits/bg_synthwave_110.wav", "gain": 0.95, "pan": 0.0, "choke_group": 4, "synth_fallback": "chord2"},
        {"slot": 22, "name": "UK GARAGE", "sample": "kits/bg_garage_130.wav", "gain": 0.95, "pan": 0.0, "choke_group": 4, "synth_fallback": "chord1"},
        {"slot": 23, "name": "DARK TRAP", "sample": "kits/bg_trap_fm_140.wav", "gain": 0.95, "pan": 0.0, "choke_group": 4, "synth_fallback": "chord2"},
    ]

    # --- 5 Beat Highway Lessons (French House -> Synthwave -> UK Garage -> 808 Trap -> Electro Funk) ---
    mg1 = []
    for bar in range(4):
        b = bar * 4.0
        mg1.extend([ev_pad(b + 0.0, 0, 122), ev_pad(b + 1.0, 0, 118), ev_pad(b + 1.0, 5, 114),
                    ev_pad(b + 2.0, 0, 120), ev_pad(b + 3.0, 0, 118), ev_pad(b + 3.0, 5, 116)])
        if bar == 3:
            mg1.append(ev_pad(b + 3.5, 5, 108))

    mg2 = []
    for bar in range(4):
        b = bar * 4.0
        for h in range(8):
            mg2.append(ev_pad(b + h * 0.5, 2, 92 if h % 2 == 0 else 74))
        mg2.extend([ev_pad(b + 0.0, 0, 122), ev_pad(b + 1.0, 1, 118), ev_pad(b + 2.0, 0, 118), ev_pad(b + 3.0, 1, 120)])
        if bar == 3:
            mg2.extend([ev_pad(b + 2.5, 0, 114), ev_pad(b + 3.5, 1, 112)])

    mg3 = []
    for bar in range(4):
        b = bar * 4.0
        # Classic UK Garage 2-step skip: Kick on 1 & 2.5, Snare on 2 & 4, offbeat hats!
        for h in range(4):
            mg3.append(ev_pad(b + h + 0.5, 2, 96))
        mg3.extend([ev_pad(b + 0.0, 0, 122), ev_pad(b + 1.0, 1, 116), ev_pad(b + 2.5, 0, 116), ev_pad(b + 3.0, 1, 118)])
        if bar == 3:
            mg3.extend([ev_pad(b + 1.75, 1, 96), ev_pad(b + 3.5, 3, 92)])
        else:
            mg3.append(ev_pad(b + 3.5, 2, 86))

    mg4 = []
    for bar in range(4):
        b = bar * 4.0
        for h in range(8):
            mg4.append(ev_pad(b + h * 0.5, 2, 90 if h % 2 == 0 else 74))
        mg4.extend([ev_pad(b + 0.0, 4, 124), ev_pad(b + 1.5, 4, 114), ev_pad(b + 2.0, 5, 120)])
        if bar == 3:
            mg4.extend([ev_pad(b + 3.25, 2, 88), ev_pad(b + 3.5, 4, 118), ev_pad(b + 3.75, 2, 92)])
        else:
            mg4.append(ev_pad(b + 2.75, 4, 112))

    mg5 = []
    for bar in range(4):
        b = bar * 4.0
        for h in range(8):
            mg5.append(ev_pad(b + h * 0.5, 2, 94 if h % 2 == 0 else 76))
        mg5.extend([ev_pad(b + 0.0, 0, 122), ev_pad(b + 1.0, 1, 118), ev_pad(b + 1.5, 0, 112),
                    ev_pad(b + 2.5, 0, 116), ev_pad(b + 3.0, 1, 118), ev_pad(b + 3.5, 3, 92)])
        if bar == 3:
            mg5.append(ev_pad(b + 3.75, 1, 108))

    # --- 3 Beat Builder Projects (expanding total Beat Builder songs from 2 -> 5!) ---
    bld_french = sort_events(
        [ev_pad(b, 0, 120) for b in (0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0)]
        + [ev_pad(b, 1, 114) for b in (1.0, 3.0, 5.0, 7.0)]
        + [ev_pad(b, 2, 92) for b in (0.5, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5)]
        + [ev_pad(0.0, 12, 104), ev_pad(2.0, 13, 104), ev_pad(4.0, 14, 104), ev_pad(6.0, 15, 104)]
    )

    bld_synthwave = sort_events(
        [ev_pad(0.0, 12, 106), ev_pad(2.0, 13, 106), ev_pad(4.0, 14, 106), ev_pad(6.0, 15, 106)]
        + [ev_pad(b, 1, 118) for b in (1.0, 3.0, 5.0, 7.0)]
        + [ev_pad(b, 0, 120) for b in (0.0, 2.0, 2.5, 4.0, 6.0, 6.5)]
        + [ev_pad(h * 0.5, 2, 88) for h in range(16)]
    )

    bld_trap = sort_events(
        [ev_pad(b, 0, 122) for b in (0.0, 1.5, 4.0, 5.5, 7.0)]
        + [ev_pad(b, 1, 118) for b in (2.0, 6.0)]
        + [ev_pad(h * 0.5, 2, 90) for h in range(16)]
        + [ev_pad(0.0, 12, 104), ev_pad(4.0, 13, 104)]
    )

    # --- 2 Ear Detective Cases ---
    ear_sw = sort_events([
        ev_pad(0.0, 0, 120), ev_pad(1.0, 1, 116), ev_pad(2.0, 0, 118), ev_pad(3.0, 1, 116),
        ev_pad(4.0, 0, 120), ev_pad(5.0, 1, 116), ev_pad(6.0, 0, 118), ev_pad(6.5, 0, 114), ev_pad(7.0, 1, 118),
    ])
    ear_ukg = sort_events([
        ev_pad(0.0, 0, 120), ev_pad(0.5, 2, 92), ev_pad(1.0, 1, 116), ev_pad(1.5, 2, 92),
        ev_pad(2.5, 0, 116), ev_pad(3.0, 1, 118), ev_pad(3.5, 2, 92),
        ev_pad(4.0, 0, 120), ev_pad(4.5, 2, 92), ev_pad(5.0, 1, 116), ev_pad(5.5, 2, 92),
        ev_pad(6.5, 0, 116), ev_pad(7.0, 1, 118), ev_pad(7.5, 2, 92),
    ])

    # --- 2 Knob & Filter Labs ---
    knob_bg_house = sort_events([
        ev_bg(0.0, 20, 108),
        ev_bg(0.0, 0, 100), ev_bg(1.0, 0, 96), ev_bg(1.0, 5, 92), ev_bg(2.0, 0, 98), ev_bg(3.0, 0, 96), ev_bg(3.0, 5, 94),
        ev_bg(4.0, 0, 100), ev_bg(5.0, 0, 96), ev_bg(5.0, 5, 92), ev_bg(6.0, 0, 98), ev_bg(7.0, 0, 96), ev_bg(7.0, 5, 94),
    ])
    knob_bg_sw = sort_events([
        ev_bg(0.0, 21, 108),
        ev_bg(0.0, 0, 100), ev_bg(1.0, 1, 96), ev_bg(2.0, 0, 98), ev_bg(3.0, 1, 96),
        ev_bg(4.0, 0, 100), ev_bg(5.0, 1, 96), ev_bg(6.0, 0, 98), ev_bg(7.0, 1, 96),
    ])

    lessons = [
        {
            "id": "mg-hw-01-french-house",
            "title": "FRENCH HOUSE 4x4 (2 PADS)",
            "subtitle": "909 Kick & Clap over filtered disco chords",
            "tip": "Just 2 pads! Drive P1 909 Kick every beat & layer P6 Clap on 2 & 4.",
            "tier": 1,
            "mode": "beat_highway",
            "bpm": 122,
            "bars": 4,
            "count_in_beats": 4,
            "notes": sort_events(mg1),
            "backing": [ev_bg(0.0, 20, 108), ev_bg(8.0, 20, 108)],
        },
        {
            "id": "mg-hw-02-synthwave",
            "title": "80S SYNTHWAVE (3 PADS)",
            "subtitle": "Driving 8th hats & big 909 snare over arps",
            "tip": "Feel the 80s Outrun pulse! Steady P3 hats + big 909 Snare on 2 & 4.",
            "tier": 2,
            "mode": "beat_highway",
            "bpm": 110,
            "bars": 4,
            "count_in_beats": 4,
            "notes": sort_events(mg2),
            "backing": [ev_bg(0.0, 21, 108), ev_bg(8.0, 21, 108)],
        },
        {
            "id": "mg-hw-03-uk-garage",
            "title": "UK GARAGE 2-STEP (3 PADS)",
            "subtitle": "Bouncy skip-beat kick & offbeat hats",
            "tip": "UK Garage skips beat 3 kick and hits 2.5 instead! Press LOOP to master.",
            "tier": 2,
            "mode": "beat_highway",
            "bpm": 130,
            "bars": 4,
            "count_in_beats": 4,
            "notes": sort_events(mg3),
            "backing": [ev_bg(0.0, 22, 108), ev_bg(8.0, 22, 108)],
        },
        {
            "id": "mg-hw-04-808-trap",
            "title": "MODERN 808 TRAP (4 PADS)",
            "subtitle": "F-minor 808 Sub, half-time Clap & hat roll",
            "tip": "Slam P5 808 Sub with P6 Clap on beat 3! Watch the Bar-4 hat roll.",
            "tier": 3,
            "mode": "beat_highway",
            "bpm": 140,
            "bars": 4,
            "count_in_beats": 4,
            "notes": sort_events(mg4),
            "backing": [ev_bg(0.0, 23, 110), ev_bg(8.0, 23, 110)],
        },
        {
            "id": "mg-hw-05-electro-funk",
            "title": "ELECTRO FUNK (4 PADS)",
            "subtitle": "Syncopated 909 break + offbeat Open Hat",
            "tip": "Full 4-pad pocket over French disco bass. Press LOOP for tricky bars!",
            "tier": 4,
            "mode": "beat_highway",
            "bpm": 122,
            "bars": 4,
            "count_in_beats": 4,
            "notes": sort_events(mg5),
            "backing": [ev_bg(0.0, 20, 106), ev_bg(8.0, 20, 106)],
        },
        {
            "id": "mg-bld-01-french-house",
            "title": "BUILD: FRENCH HOUSE",
            "subtitle": "Layer 909 Kick, Snare, Offbeat Hat & Juno",
            "tip": "Build a 4-on-the-floor disco banger layer by layer, then Live Mute Jam!",
            "tier": 1,
            "mode": "layer_builder",
            "sample_first": False,
            "bpm": 122,
            "bars": 2,
            "count_in_beats": 4,
            "notes": bld_french,
            "backing": [ev_bg(0.0, 16, 94), ev_bg(2.0, 17, 94), ev_bg(4.0, 18, 94), ev_bg(6.0, 19, 94)],
        },
        {
            "id": "mg-bld-02-synthwave",
            "title": "BUILD: 80S SYNTHWAVE",
            "subtitle": "Chords-first Juno progression + retro 909",
            "tip": "Lay down the 4 Juno chords (P13-P16) first, then add big 80s drums!",
            "tier": 2,
            "mode": "layer_builder",
            "sample_first": True,
            "bpm": 110,
            "bars": 2,
            "count_in_beats": 4,
            "notes": bld_synthwave,
            "backing": [ev_bg(0.0, 16, 92), ev_bg(2.0, 17, 92), ev_bg(4.0, 18, 92), ev_bg(6.0, 19, 92)],
        },
        {
            "id": "mg-bld-03-trap-drop",
            "title": "BUILD: 808 TRAP DROP",
            "subtitle": "Half-time Trap kick, snare, hats & synths",
            "tip": "Half-time pocket: Snare on beat 3, fast hats on top, dark Juno chords!",
            "tier": 3,
            "mode": "layer_builder",
            "sample_first": False,
            "bpm": 136,
            "bars": 2,
            "count_in_beats": 4,
            "notes": bld_trap,
            "backing": [ev_bg(0.0, 16, 96), ev_bg(4.0, 17, 96)],
        },
        {
            "id": "mg-ear-01-synthwave",
            "title": "CASE 1: SYNTHWAVE DRIVE",
            "subtitle": "Mimic the 2-pad 80s kick/snare by ear",
            "tip": "Listen to the bar-2 double kick! Tap along freely, then B3 MY TURN.",
            "tier": 1,
            "mode": "ear_echo",
            "bpm": 110,
            "bars": 2,
            "count_in_beats": 4,
            "notes": ear_sw,
            "backing": [ev_bg(0.0, 21, 100)],
        },
        {
            "id": "mg-ear-02-uk-garage",
            "title": "CASE 2: UK GARAGE 2-STEP",
            "subtitle": "Crack the 3-pad skip-beat groove by ear",
            "tip": "Notice the hats hit on the offbeats & kick skips beat 3! B2 for hints.",
            "tier": 2,
            "mode": "ear_echo",
            "bpm": 130,
            "bars": 2,
            "count_in_beats": 4,
            "notes": ear_ukg,
            "backing": [ev_bg(0.0, 22, 100)],
        },
        {
            "id": "mg-knob-01-french-filter",
            "title": "LAB 1: FRENCH FILTER",
            "subtitle": "Daft-style LPF sweep & resonant disco peak",
            "tip": "Explore LPF + Resonance in Sandbox, then match the club sweep by ear!",
            "tier": 1,
            "mode": "knob_lab",
            "bpm": 122,
            "bars": 2,
            "count_in_beats": 0,
            "backing": knob_bg_house,
            "targets": [
                {
                    "label": "FILTERED DISCO INTRO",
                    "cue": "Muffle the highs with K1 LPF!",
                    "knob": "k1",
                    "fx": "lpf",
                    "target": 0.28,
                    "tol": 0.11,
                    "hold": 0.8,
                    "init_lpf": 0.92,
                    "init_reso": 0.25,
                },
                {
                    "label": "BRIGHT CLUB DROP",
                    "cue": "Open K1 LPF wide & add K2 Reso!",
                    "knob": "k1",
                    "fx": "lpf",
                    "target": 0.86,
                    "knob2": "k2",
                    "fx2": "reso",
                    "target2": 0.62,
                    "tol": 0.12,
                    "hold": 0.8,
                    "init_lpf": 0.30,
                    "init_reso": 0.15,
                },
            ],
        },
        {
            "id": "mg-knob-02-synthwave-gate",
            "title": "LAB 2: 80S GATE CHOP",
            "subtitle": "Rhythmic stereo slicer & HPF tension",
            "tip": "Chop the Synthwave arpeggio into a trance gate, then thin the lows!",
            "tier": 2,
            "mode": "knob_lab",
            "bpm": 110,
            "bars": 2,
            "count_in_beats": 0,
            "backing": knob_bg_sw,
            "targets": [
                {
                    "label": "DEEP TRANCE GATE",
                    "cue": "Push K2 Gate Depth high to chop!",
                    "knob": "k2",
                    "fx": "gate_depth",
                    "target": 0.82,
                    "tol": 0.11,
                    "hold": 0.8,
                    "init_gate_rate": 0.60,
                    "init_gate_depth": 0.10,
                },
                {
                    "label": "RADIO HPF BREAK",
                    "cue": "Sweep K3 HPF up to thin the bass!",
                    "knob": "k3",
                    "fx": "hpf",
                    "target": 0.64,
                    "tol": 0.11,
                    "hold": 0.8,
                    "init_hpf": 0.05,
                    "init_gate_depth": 0.0,
                },
            ],
        },
    ]

    manifest = {
        "id": "03-modern-grooves",
        "title": "MODERN GROOVES",
        "author": "MPC Quest",
        "license": "CC-BY-4.0",
        "version": "0.6.0",
        "kit": kit,
        "backing_kit": backing_kit,
        "lessons": lessons,
    }
    cpath = cdir / "cartridge.json"
    cpath.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Created {cpath} ({len(lessons)} lessons)")


def update_index_json() -> None:
    idx_path = ROOT / "cartridges/index.json"
    index = {
        "cartridges": [
            {
                "slug": "01-day-one-beats",
                "title": "DAY ONE TO PRO",
                "author": "MPC Quest",
            },
            {
                "slug": "02-chop-and-melody",
                "title": "CHOP & MELODY LAB",
                "author": "MPC Quest",
            },
            {
                "slug": "03-modern-grooves",
                "title": "MODERN GROOVES",
                "author": "MPC Quest",
            },
        ]
    }
    idx_path.write_text(json.dumps(index, indent=2) + "\n", encoding="utf-8")
    print(f"Updated {idx_path}")


if __name__ == "__main__":
    upgrade_cartridge_01()
    build_cartridge_03()
    update_index_json()
    print("Done! Run tools/lint_cartridge.py to verify.")
