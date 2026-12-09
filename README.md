# MPC Quest OS

A gamified, standalone tutorial OS for the **Akai Professional MPC Sample** (Firmware `1.4.0.8`) with an instant zero-overhead **Browser Simulator**.

MPC Quest teaches beatmaking, finger drumming, and hardware layout through hands-on play. Skills transfer directly to Akai Stock OS, SampQOL OS, Melodee, and RHYTHMER.

## Why 4 lanes x 4 colors works on a 2.4" screen

Squeezing 16 lanes onto a 320x240 display is unreadable. MPC Quest maps the physical 4x4 RGB pad grid to **4 wide vertical lanes (columns 1 to 4)** and **4 distinct row colors**:

| Physical row | Pads | Color | Default musical role |
| --- | --- | --- | --- |
| Row 1 (bottom) | Pads 1 to 4 | Cyan (`#00E5FF`) | Kick, Sub, Bass |
| Row 2 | Pads 5 to 8 | Amber (`#FFAA00`) | Snare, Clap, Rimshot |
| Row 3 | Pads 9 to 12 | Magenta (`#FF33CC`) | Hi-Hats, Percussion, Chops |
| Row 4 (top) | Pads 13 to 16 | Lime (`#55FF44`) | Chords, Accents, FX |

Target pads pre-glow dimly on the physical hardware 1 beat early, ramp to full brightness on the hit, and flash Green (Perfect), Amber (Good), or Red (Miss) on impact.

## Current features (Phase 1)

- **4x4 Pad Campaign Map:** physical RGB pads act as your level grid with `S / A / B / C` ranks and unlock progression saved to `MPC-Quest/save.json`.
- **4-Lane Color-Coded Beat Highway:** immediate < 5 ms audio playback on every pad hit, timing offset meter (`EARLY | LATE`), combo multipliers (`x2 / x3 / x4`), Watch Demo vs. Play toggle (`B2`), Practice Speed (`60% / 80% / 100%` on the Data Wheel), Ghost Beat guide mix (`K1`), and live master low-pass filter (`K2` cutoff, `K3` resonance).
- **Starter cartridge (`01-day-one-beats`):** 5 tiered finger-drumming lessons from a 2-pad 85 BPM beat up to a 4-row Boss Jam, bundled with CC0/open drum WAVs.
- **Zero-overhead Browser Simulator (`web/`):** compiles the exact same C++17 core engine to `web/mpc_quest.wasm`. None of the browser code is compiled into the ARM64 MPC binary.
- **Native 1.4.0.8 hardware support:** Linux DRM/KMS (`/dev/dri/card0`), ALSA 44.1 kHz stereo audio, RawMIDI pad/button/knob I/O + Akai RGB pad SysEx, and **MP Selector Standard v1 (`mpselector.txt`)**.

## Try it in your browser (no MPC required)

```bash
python3 tools/build.py serve
```

Open `http://127.0.0.1:8080/web/` and click **Enable Audio** (or tap any pad).

Keyboard layout mirrors the 4x4 physical pads:
- Row 4 (top, Lime): `1 2 3 4`
- Row 3 (Magenta): `Q W E R`
- Row 2 (Amber): `A S D F`
- Row 1 (bottom, Cyan): `Z X C V`
- Soft keys `B1 / B2 / B3`: `J / K / L`
- `Space`: Play / Start, `Esc`: Stop / Back, `[` / `]`: Wheel / Practice Speed

## Install on Akai MPC Sample (1.4.0.8)

Requires Developer Mode enabled on Firmware `1.4.0.8` (`SHIFT + Pad 8 -> MIDI Config -> Dev Enhancements`).

### Option A: With MP Selector 1.3.1+ (recommended)

1. Build the release package (`python3 tools/build.py mpc`), which generates `dist/MPC-Quest-v0.1.0-mpc14.zip`.
2. Copy the `autorun/` folder contents (`mpselector.txt`, `start.sh`, `mpc-quest`) into your MP Selector app folder (for example `/SD/apps/MPC-Quest/`).
3. Copy `MPC-Quest/` (`MPC-Quest/cartridges/01-day-one-beats/...`) to the root of your microSD card.
4. Select **MPC Quest** in MP Selector. Press `SHIFT + STOP` at any time to exit cleanly back to MP Selector.

### Option B: Standalone microSD boot

1. Extract `dist/MPC-Quest-v0.1.0-mpc14.zip` directly to the root of your microSD card (`autorun.sh`, `autorun/`, and `MPC-Quest/`).
2. Insert the card, power on the MPC Sample, and accept the autorun prompt.
3. Press `SHIFT + STOP` to exit back to Stock MPC OS.

## Building from source

Requires Python 3 and Zig 0.17+ (`zig` in `PATH`).

```bash
python3 tools/build.py test   # Run C++17 core unit tests + cartridge linter
python3 tools/build.py web    # Build web/mpc_quest.wasm (Browser Simulator)
python3 tools/build.py mpc    # Cross-compile ARM64 binary + SD card ZIP
python3 tools/build.py all    # Run all three
```

## Contributing new cartridges

You do not need to write C++ to add lessons, genres, or custom challenges. See [CONTRIBUTING.md](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md) for the declarative `cartridge.json` format, validator (`tools/lint_cartridge.py`), and Browser Simulator playtest workflow.

## Roadmap

- **Phase 1 (shipped):** Core C++17 engine, 4-lane color-coded Finger Drumming Highway, Campaign Map, `01-day-one-beats` starter cartridge, Browser Simulator, and 1.4.0.8 ARM64 build.
- **Phase 2:** `shortcut_dojo` (hardware `SHIFT + Pad` combo speed drills) and `knob_lab` (`K1-K3` cutoff/reso/FX matching).
- **Phase 3:** `chop_lab` (waveform transient sniper + flip highway), `ear_echo` (2-bar call-and-response scale trainer), and `.xpj` project export.

## License

Engine and tools are licensed under [MIT](LICENSE). Starter cartridge assets in `cartridges/01-day-one-beats/` use CC0-1.0 / Dirt-Samples open drum hits.
