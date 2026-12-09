# AGENTS.md

Instructions for AI coding agents working on `mattaereal/mpc-quest`.

## Architecture rules

1. **Keep `src/core/` 100% portable and zero-allocation.**
   - No OS headers (`<unistd.h>`, `<fcntl.h>`, `<pthread.h>`, ALSA, DRM) in `src/core/`.
   - No `malloc`, `new`, `std::vector`, `std::string`, exceptions, or RTTI in `src/core/`.
   - Everything in `src/core/` must compile cleanly under both `aarch64-linux-gnu.2.31` (MPC hardware) and `wasm32-freestanding` (Browser Simulator).
2. **Zero browser overhead on MPC hardware.**
   - `src/platform/web/` and `web/` must never be compiled or linked into `dist/mpc-quest`.
3. **Target Akai MPC Sample Firmware 1.4.0.8 accurately.**
   - Display uses Linux DRM/KMS (`/dev/dri/card0`), never legacy `/dev/fb0`.
   - Audio is locked at `44,100 Hz` stereo `S32_LE` (AK4558 codec via ALSA). Never allocate or lock on the audio thread.
   - SD cards mount `noexec`: launchers must copy the binary to `/run` before executing.
   - Keep `packaging/autorun/mpselector.txt` compliant with MP Selector Standard v1.
4. **4-lane x 4-row-color UX invariant.**
   - Physical pads 0..15 map to `col = pad & 3` (4 screen lanes) and `row = (pad >> 2) & 3` (Cyan, Amber, Magenta, Lime).

## How to add a new community cartridge (no C++ required)

1. Create a folder `cartridges/<slug>/` using lowercase alphanumeric characters and hyphens (example: `cartridges/02-lofi-hiphop/`).
2. Add `cartridge.json` conforming to `schemas/cartridge.schema.json`:
   - `license` must be open (`CC0-1.0`, `MIT`, `CC-BY-4.0`, or `CC-BY-SA-4.0`). Never commit copyrighted commercial samples.
   - `kit` entries map pads `0..15` (0-based; Pad 1 = `0`, Pad 16 = `15`) to WAV files under `kits/` (<= 1 MB per WAV, <= 5 MB total kit recommended) plus a `synth_fallback`.
   - `lessons` entries support 1..16 lessons per cartridge, `tier` 1..4, `bpm` 40..220, `bars` 1..32, and `notes` with `beat` in `[0, bars * 4)` and `pad` in `0..15`.
3. Add `LICENSE.txt` documenting sample provenance.
4. Validate with:
   ```bash
   python3 tools/lint_cartridge.py cartridges/<slug>
   ```
5. Playtest immediately in the Browser Simulator:
   ```bash
   python3 tools/build.py serve
   ```
   Open `http://127.0.0.1:8080/web/` and load `cartridges/<slug>/cartridge.json` using the **Load cartridge.json** button.

## Verification commands before opening a PR

```bash
python3 tools/build.py all
```

All C++ unit tests, cartridge linter checks, `web/mpc_quest.wasm`, and `dist/mpc-quest` ARM64 builds must pass with zero warnings.
