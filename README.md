# MPC Quest OS

A gamified, standalone tutorial OS for the **Akai Professional MPC Sample** (Firmware `1.4.0.8`) with an instant zero-overhead **Browser Simulator**.

MPC Quest teaches beatmaking, finger drumming, and hardware layout through hands-on play. Skills transfer directly to Akai Stock OS, SampQOL OS, Melodee, and RHYTHMER.

## Why 4 lanes x 4 colors works on a 2.4" screen

Squeezing 16 lanes onto a 320x240 display is unreadable. MPC Quest maps the physical 4x4 RGB pad grid to **4 wide vertical lanes (columns 1 to 4)** and **4 distinct row colors**, and lets you toggle between two proven ergonomic pad layouts (`B2` / `PAD BANK`):

### Standard layout (Akai MPC / Melodics)

| Physical row | Lane 1 | Lane 2 | Lane 3 | Lane 4 |
| --- | --- | --- | --- | --- |
| Row 1 (Cyan, Core Kit) | P1: Kick | P2: Snare | P3: Closed Hat | P4: Open Hat |
| Row 2 (Amber, Variations) | P5: 808 Kick | P6: Clap | P7: Alt Hat | P8: Ride |
| Row 3 (Magenta, Toms/Perc) | P9: Lo Tom | P10: Rimshot | P11: Hi Tom | P12: Perc |
| Row 4 (Lime, Chops/Chords) | P13: Dm9 | P14: G13 | P15: Cmaj9 | P16: A7 |

### Mirrored layout (Quest for Groove two-hand symmetric)

Duplicates Kick, Snare, and Hi-Hat across both hands (`P1/P4` Kick, `P2/P3` Snare, `P5/P7` Closed Hat) so fast 16th-note breaks and Drum & Bass rolls alternate naturally left-right. Either hand scores cleanly.

## Current features (v0.2.0)

- **9-Lesson Day-1 to Pro campaign (`01-day-one-beats`):** smooth step-by-step progression from a 2-pad 80 BPM pulse -> Double Kick Bounce -> Meet the Hi-Hat -> Essential 8th Groove -> House Four-on-the-Floor -> 90s Boom Bap -> Liquid Drum & Bass -> **Ear Echo** -> **Final Project: Build a Beat**.
- **Musical backing tracks (`backing`):** synced Fender Rhodes chords (`jRhodes3d`) and deep analog/Reese basslines play behind every lesson at `60%`, `80%`, or `100%` practice speed with zero pitch artifacts (`K2` Backing Volume).
- **Three playable modes:**
  - `beat_highway`: 4-lane color-coded rhythm highway with Watch Demo (`B2`), true row-color pad LED cues, `K1` Ghost Guide (off by default in Play mode), and `K3` Live Master Filter.
  - `ear_echo`: 2-bar call-and-response memory trainer where you listen to a beat and reproduce it by ear without scrolling lanes.
  - `layer_builder`: live 2-bar looping 4-layer MPC step sequencer where you record Kicks -> Snares/Claps -> Hi-Hats -> Rhodes Chords sound by sound.
- **System & Power menu:** press the physical **Power button**, **`SHIFT + Pad 1`**, or **`SHIFT + STOP`** at any time to choose **Exit to MP Selector**, **Reboot MPC**, or **Power Off**.
- **Zero-overhead Browser Simulator (`web/`):** compiles the exact same C++17 core engine to `web/mpc_quest.wasm`. None of the browser code is compiled into the ARM64 MPC binary.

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

1. Build the release package (`python3 tools/build.py mpc`), which generates `dist/MPC-Quest-v0.2.0-mpc14.zip`.
2. Copy the `autorun/` folder (`mpselector.txt`, `start.sh`, `mpc-quest`) into `/SD/firmware/mpc-quest/autorun/` and copy `cover.rgb565` into `/SD/firmware/mpc-quest/`.
3. Copy `MPC-Quest/` (`MPC-Quest/cartridges/01-day-one-beats/...`) to the root of your microSD card.
4. Select **MPC Quest** in MP Selector. Press **Power** or **`SHIFT + STOP`** at any time to Exit, Reboot, or Power Off.

### Option B: Standalone microSD boot

1. Extract `dist/MPC-Quest-v0.2.0-mpc14.zip` directly to the root of your microSD card (`autorun.sh`, `autorun/`, and `MPC-Quest/`).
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

You do not need to write C++ to add lessons, genres, or custom challenges. See [CONTRIBUTING.md](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md) for the declarative `cartridge.json` format, validator (`tools/lint_cartridge.py`), and Browser Simulator playtest workflow.

## License

Engine and tools are licensed under [MIT](LICENSE). Starter cartridge assets in `cartridges/01-day-one-beats/` use Dirt-Samples drums and `jRhodes3d` electric piano chords (CC BY 4.0).
