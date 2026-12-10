# MPC Quest OS

A gamified, standalone tutorial OS for the **Akai Professional MPC Sample** (Firmware `1.4.0.8`) with a live zero-overhead **Browser Simulator**.

MPC Quest teaches beatmaking, finger drumming, MPC hardware shortcuts, and sound design through hands-on play. Skills transfer directly to Akai Stock OS, SampQOL OS, Melodee, and RHYTHMER.

## Why 4 lanes x 4 colors works on a 2.4" screen

Squeezing 16 lanes onto a 320x240 display is unreadable. MPC Quest maps the physical 4x4 RGB pad grid to **4 wide vertical lanes (columns 1 to 4)** and **4 distinct row colors**, and lets you toggle between two proven ergonomic pad layouts (`B2` / `PAD BANK`):

### Standard layout (Akai MPC / Melodics)

| Physical row | Lane 1 | Lane 2 | Lane 3 | Lane 4 |
| --- | --- | --- | --- | --- |
| Row 1 (Cyan, Core Kit) | P1: Kick (`L1`) | P2: Snare (`L2`) | P3: Closed Hat (`R2`) | P4: Open Hat (`R3`) |
| Row 2 (Amber, Variations) | P5: 808 Kick | P6: Clap | P7: Alt Hat | P8: Ride |
| Row 3 (Magenta, Toms/Perc) | P9: Lo Tom | P10: Rimshot | P11: Hi Tom | P12: Perc |
| Row 4 (Lime, Chops/Chords) | P13: Dm9 | P14: G13 | P15: Cmaj9 | P16: A7 |

### Mirrored layout (Quest for Groove two-hand symmetric)

Duplicates Kick, Snare, and Hi-Hat across both hands (`P1/P4` Kick, `P2/P3` Snare, `P5/P7` Closed Hat) so fast 16th-note breaks and Drum & Bass rolls alternate naturally left-right. Either hand scores cleanly.

## Features (v0.4.0)

- **Crimson Lotus hacker boot & glitch transitions:** 1.25 s skippable Bayer-dithered pixel-art lotus boot loader with hex rain and scanline sweep, plus stateless 4-band slice-tear screen transitions (zero input lockout).
- **6-Mode Challenge Hub (all 22 challenges unlocked Day 1, Pads 1 to 6):**
  1. **Beat Highway:** 7 progressive 4-lane color-coded tracks (Day-1 pulse to Liquid DnB) with Rhodes/bass backing tracks, Watch Demo (`B2`), `PLAY` Play/Pause, `K1` Ghost Guide (0% default), `K2` Backing Volume, and `K3` Live Master Filter.
  2. **Ear Detective:** 4 graduated listen-and-mimic puzzles starting at 78 BPM with 2 pads. Tap freely over the looping mystery beat, step through the 4-level non-destructive Hint Ladder (`B2`), and press `B3` for a 4-beat count-in + solo grading.
  3. **Beat Builder (Strict / Free + Live Mute Jam):** 2 guided projects (Drum-First Boom Bap and Sample-First MPC Chord Flip). Locked per-instrument colors (**Kick = Cyan**, **Snare = Amber**, **Hi-Hat = Magenta**, **Chords = Lime**) match screen rows and physical pads 1:1. Includes Data Wheel single-step deletion (`WHEEL PUSH`), `ERASE` Undo + `ERASE + Pad` / live playhead erase, `SHIFT + -/+` Undo/Redo, and `MUTE` / `P9-P12` Live Track Mute Jam.
  4. **Posture & Layout Lab:** Split-view interactive 4x4 pad map + top-down 2-hand POV finger capsule diagram using piano finger numbers (`1=Thumb` to `5=Pinky`), live tap animation, Standard/Mirrored layout toggle (`PAD BANK` / `B2`), and a 74 BPM Warmup Drill (`B3`).
  5. **Shortcut Dojo:** 3 tiers covering 12 essential Akai MPC Sample 1.4.0.8 shortcuts (`SAMPLE SELECT`, `SHIFT+P13 TRIM`, `ERASE`, `SHIFT+P16 PROJECT`, `SHIFT+P1 FULL LEVEL`, `NOTE REPEAT`, `CHOP`, `SHIFT+P14 TIME CORRECT`, `16 LEVELS`, `SHIFT+P3 DOUBLE SEQ`, `MUTE`, `SHIFT+P11 RESAMPLE`) with musical Before->After audio payoffs and 3-stage anti-panic pacing.
  6. **Knob & Filter Lab:** 6 sound-design ear-training labs (Underwater LPF, Acid Resonance, High-Pass Bass Room, Stereo Pan, 1/16th Rhythmic Gate Chop, 3-Knob Build-Up Drop) with smoothed Cytomic SVF + HPF + cross-pan + smooth tempo-synced gate, Guided vs. Blind Ear modes, `B2` Peek Target A/B, and AC50 absolute pot catch-up protection.
- **Settings & Customization (`SHIFT + Pad 16` or `B1` on Hub):** matches the real MPC `SHIFT + P16` Project menu. Live-preview and save **6 color themes** (`Night Deck`, `MPC Classic`, `Studio Day`, `Vintage LCD`, `Synthwave`, `High Contrast`) and **3 font styles** (`Modern Sans`, `Bold Display`, `Retro Pixel`), plus Pad Layout, Beat Builder default, Knob Lab mode, Controls Guide, and two-step Save Reset.
- **Power & OS Switcher Modal (`POWER`, `SHIFT + STOP`, or `SHIFT + WHEEL PUSH`):** pops up cleanly over your current screen with options to **Stay**, **Launch Stock MPC App without rebooting**, **Exit to MP Selector**, **Reboot**, or **Power Off** (with explicit confirmation before Reboot or Power Off).
- **Zero-overhead Browser Simulator (`web/`):** compiles the exact same C++17 core engine to `web/mpc_quest.wasm`, with full 25-button AC50 faceplate, `e.code` keyboard combos (`Shift + 1..4` works), smart-latch mouse `SHIFT`, and automatic 48 kHz -> 44.1 kHz resampling. None of the browser code is compiled into the ARM64 MPC binary.

## Try it in your browser (no MPC required)

Open the live GitHub Pages simulator at `https://mattaereal.github.io/mpc-quest/` or run locally:

```bash
python3 tools/build.py serve
```

Open `http://127.0.0.1:8080/web/` and click **Enable Audio** (or tap any pad).

## Install on Akai MPC Sample (1.4.0.8)

Requires Developer Mode enabled on Firmware `1.4.0.8` (`SHIFT + Pad 8 -> MIDI Config -> Dev Enhancements`).

### Option A: With MP Selector 1.3.1+ (recommended)

1. Download `MPC-Quest-v0.4.0-mpc14.zip` from Releases (or run `python3 tools/build.py mpc`).
2. Copy the `autorun/` folder (`mpselector.txt`, `start.sh`, `mpc-quest`) into `/SD/firmware/mpc-quest/autorun/` and copy `cover.rgb565` into `/SD/firmware/mpc-quest/`.
3. Copy `MPC-Quest/` (`MPC-Quest/cartridges/01-day-one-beats/...`) to the root of your microSD card.
4. Select **MPC Quest** in MP Selector. Press **Power** or **`SHIFT + STOP`** at any time to Exit, Reboot, or Power Off.

### Option B: Standalone microSD boot

1. Extract `MPC-Quest-v0.4.0-mpc14.zip` directly to the root of your microSD card (`autorun.sh`, `autorun/`, and `MPC-Quest/`).
2. Insert the card, power on the MPC Sample, and accept the autorun prompt.

## Building from source

Requires Python 3 and Zig 0.17+ (`zig` in `PATH`).

```bash
python3 tools/build.py test   # Run C++17 core unit tests + cartridge linter
python3 tools/build.py web    # Build web/mpc_quest.wasm (Browser Simulator)
python3 tools/build.py mpc    # Cross-compile ARM64 binary + SD card ZIP
python3 tools/build.py all    # Run all three
```

## Contributing new cartridges

You do not need to write C++ to add lessons, genres, Shortcut Dojo packs, or Knob Labs. See [CONTRIBUTING.md](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md) for the declarative `cartridge.json` format, validator (`tools/lint_cartridge.py`), and Browser Simulator playtest workflow.

## License

Engine and tools are licensed under [MIT](LICENSE). Starter cartridge assets in `cartridges/01-day-one-beats/` use Dirt-Samples drums and `jRhodes3d` electric piano chords (CC BY 4.0).
