# MPC Quest OS

A gamified, standalone tutorial OS for the **Akai Professional MPC Sample** on Firmware `1.4.0.8`, paired with a zero-overhead **Browser Simulator**.

MPC Quest teaches beatmaking, finger drumming, sample chopping, melodic 16-Levels playing, MPC hardware shortcuts, and sound design through hands-on play. Skills transfer directly to Akai Stock OS, SampQOL OS, Melodee, and RHYTHMER.

## Why 4 lanes by 4 colors works on a 2.4-inch screen

Squeezing 16 lanes onto a 320x240 display makes notes unreadable. MPC Quest maps the physical 4x4 RGB pad grid to **4 vertical lanes across columns 1 to 4** and **4 row colors**. Press `B2` or `PAD BANK` to toggle between two ergonomic pad layouts.

### Standard layout, Akai MPC and Melodics

| Physical row | Lane 1 | Lane 2 | Lane 3 | Lane 4 |
| --- | --- | --- | --- | --- |
| Row 1, Cyan Core Kit | P1: Kick `L1` | P2: Snare `L2` | P3: Closed Hat `R2` | P4: Open Hat `R3` |
| Row 2, Amber Variations | P5: 808 Kick | P6: Clap | P7: Alt Hat | P8: Ride |
| Row 3, Magenta Toms & Perc | P9: Lo Tom | P10: Rimshot | P11: Hi Tom | P12: Perc |
| Row 4, Lime Chops & Chords | P13: Dm9 | P14: G13 | P15: Cmaj9 | P16: A7 |

### Mirrored layout, Quest for Groove two-hand symmetric

This layout duplicates Kick, Snare, and Hi-Hat across both hands: `P1` and `P4` play Kick, `P2` and `P3` play Snare, and `P5` and `P7` play Closed Hat. Fast 16th-note breaks and Drum & Bass rolls alternate naturally left to right, and either hand scores cleanly.

## What is in v0.5.0

- **Crimson Lotus boot and glitch transitions.** A 1.25 s skippable Bayer-dithered lotus boot loader runs with hex rain and scanline sweep, followed by stateless 4-band slice-tear screen transitions with zero input lockout.
- **8-Mode Challenge Hub on Pads 1 to 8, all unlocked Day 1.**
  1. **Beat Highway on Pad 1, Cyan.** Progressive 4-lane color-coded tracks with Rhodes and bass backing, Watch Demo on `B2`, Play/Pause on `PLAY`, `K1` Ghost Guide at 0% default, `K2` Backing Volume, and `K3` Live Master Filter.
  2. **Ear Detective on Pad 2, Amber.** Graduated listen-and-mimic puzzles starting at 78 BPM with 2 pads. Tap freely over the looping beat, step through the 4-level non-destructive Hint Ladder with `B2`, and press `B3` for a 4-beat count-in solo test.
  3. **Beat Builder on Pad 3, Magenta.** Guided Drum-First and Sample-First loop projects with Strict and Free modes. Locked instrument colors match screen rows and physical pads 1 to 1: Cyan for Kick, Amber for Snare, Magenta for Hi-Hat, and Lime for Chords. Supports Data Wheel single-step deletion via `WHEEL PUSH`, `ERASE` Undo and live playhead erase, `SHIFT + -/+` Undo/Redo, and Live Track Mute Jam via `MUTE` and `P9` to `P12`.
  4. **Posture & Layout Lab on Pad 4, Lime.** Split-view 4x4 pad map and top-down two-hand finger diagram using piano numbers `1` Thumb to `5` Pinky, live tap animation, Standard/Mirrored toggle on `PAD BANK` or `B2`, and a 74 BPM Warmup Drill on `B3`.
  5. **Shortcut Dojo on Pad 5, Electric Violet.** Three tiers covering 12 Akai MPC Sample `1.4.0.8` hardware shortcuts: `SAMPLE SELECT`, `SHIFT+P13` Trim, `ERASE`, `SHIFT+P16` Project, `SHIFT+P1` Full Level, `NOTE REPEAT`, `CHOP`, `SHIFT+P14` Time Correct, `16 LEVELS`, `SHIFT+P3` Double Seq, `MUTE`, and `SHIFT+P11` Resample. Each prompt plays a musical Before and After audio payoff across 3 pacing stages.
  6. **Knob & Filter Lab on Pad 6, Mint Teal.** Six sound-design ear-training stages built on smoothed Cytomic SVF low-pass and high-pass filters, cross-pan, and tempo-synced gate chopping, with Guided and Blind Ear modes, `B2` A/B target preview, and AC50 absolute pot catch-up protection.
  7. **Chop Lab on Pad 7, Coral Red.** Combines Transient Sniper and Flip Highway. In Part A, Transient Sniper, scrub slice start markers on zoomed sample waveforms with zero-crossing snap and compare A Clean/Yours against B Sloppy preview using `B2`. Part B moves into Flip Highway to perform the chopped sequence with Demo Flip preview on `B2`, then opens Free Chop Jam.
  8. **16-Levels Scale Lab on Pad 8, Cobalt Blue.** Maps melodic and bass intervals across all 16 pads across three stages. Stage 1 locks the root on Beat 1, Stage 2 teaches a guided phrase with `B2` Chord Tone/Demo guide, and Stage 3 opens Free In-Key Jam with Data Wheel octave shifting across `-1`, `0`, and `+1`. Pressing `16 LEVELS` toggles pad labels between Scale Degrees and Note Names.
- **Phase 5 Sandbox WAV and MPC `.xpm` Export.** A pure C++17 offline mixer renders Beat Builder loops, Chop Lab flips, Scale Lab phrases, and backing tracks to 44.1 kHz 16-bit WAV without interrupting live voices or filters. Individual Chop Lab slices and kit pads export as 16-bit mono WAVs, alongside Akai MPC `2.1` / `1.4` `.xpm` Drum and Keygroup Program XML files. The Browser Simulator downloads `mpc_quest_mix.wav` and `mpc_quest_program.xpm` directly on export.
- **Multi-Cartridge Switcher for `01-day-one-beats` and `02-chop-and-melody`.** Discovers packs from `cartridges/index.json` across up to 8 cartridge slots and 192 per-lesson save records. Switch packs on hardware via `SMP SEL` or `SHIFT + P16` Settings Row 0, or via the `Cartridge` selector in the Browser Simulator toolbar. The browser host pre-fetches `cartridge.json` and all WAV files before committing the swap inside one synchronous reload pass so playback never glitches mid-load.
- **Settings via `SHIFT + Pad 16` or `B1` on the Hub.** Mirrors the MPC `SHIFT + P16` Project menu with Cartridge selection, 6 live-preview color themes (`Night Deck`, `MPC Classic`, `Studio Day`, `Vintage LCD`, `Synthwave`, `High Contrast`), 3 fonts (`Modern Sans`, `Bold Display`, `Retro Pixel`), Pad Layout, Beat Builder default, Knob Lab mode, Controls Guide, and two-step Save Reset.
- **Power & OS Switcher Modal via `POWER`, `SHIFT + STOP`, or `SHIFT + WHEEL PUSH`.** Opens over the current screen with choices to **Stay**, **Launch Stock MPC App** without rebooting, **Exit to MP Selector**, **Reboot**, or **Power Off**. Reboot and Power Off require explicit confirmation before executing.
- **Browser Simulator in `web/`.** Compiles the exact C++17 engine and exporter to `web/mpc_quest.wasm` with a 2.5 MiB I/O buffer inside a 16 MiB WASM memory budget. Provides the full 25-button AC50 faceplate, `KeyboardEvent.code` bindings so `Shift + 1..4` works across layouts, smart-latch mouse `SHIFT`, and automatic 48 kHz to 44.1 kHz resampling. None of the browser bridge links into `dist/mpc-quest`.

## Try it in your browser

Open the hosted simulator at `https://mattaereal.github.io/mpc-quest/` or serve it locally:

```bash
python3 tools/build.py serve
```

Visit `http://127.0.0.1:8080/web/` and click **Enable Audio** or tap any pad.

## Install on Akai MPC Sample `1.4.0.8`

Developer Mode must be enabled on Firmware `1.4.0.8` via `SHIFT + Pad 8 -> MIDI Config -> Dev Enhancements`.

### Option A: MP Selector 1.3.1 or newer, recommended

1. Download `MPC-Quest-v0.5.0-mpc14.zip` from Releases, or build it with `python3 tools/build.py mpc`.
2. Copy `autorun/` containing `mpselector.txt`, `start.sh`, and `mpc-quest` into `/SD/firmware/mpc-quest/autorun/` and copy `cover.rgb565` into `/SD/firmware/mpc-quest/`.
3. Copy `MPC-Quest/` containing `MPC-Quest/cartridges/index.json`, `01-day-one-beats/`, and `02-chop-and-melody/` to the root of your microSD card.
4. Select **MPC Quest** in MP Selector. Press `POWER` or `SHIFT + STOP` at any time to Launch MPC App, Exit, Reboot, or Power Off.

### Option B: Standalone microSD boot

1. Extract `MPC-Quest-v0.5.0-mpc14.zip` to the root of your microSD card so `autorun.sh`, `autorun/`, and `MPC-Quest/` sit at top level.
2. Insert the card, power on the MPC Sample, and accept the autorun prompt.

## Building from source

Requires Python 3 and Zig `0.17+` in `PATH`, or the sibling `.sdk-tools/zigenv` toolchain checked by `tools/build.py`.

```bash
python3 tools/build.py test   # Run C++17 core unit tests and cartridge linter
python3 tools/build.py web    # Build web/mpc_quest.wasm for the Browser Simulator
python3 tools/build.py mpc    # Cross-compile ARM64 binary and SD card ZIP
python3 tools/build.py all    # Run all three targets
```

## Contributing new cartridges

You can author new beat packs, Chop Lab challenges, 16-Levels Scale Labs, Shortcut Dojo tiers, or Knob Labs without modifying C++. Read [CONTRIBUTING.md](CONTRIBUTING.md) and [AGENTS.md](AGENTS.md) for the `cartridge.json` schema, `tools/lint_cartridge.py` validation, and Browser Simulator playtesting.

## License

The engine and build tools use the [MIT](LICENSE) license. Starter cartridge audio in `cartridges/01-day-one-beats/` uses Dirt-Samples drums and `jRhodes3d` electric piano chords under CC BY 4.0.
