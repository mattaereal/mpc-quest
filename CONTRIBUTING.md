# Contributing to MPC Quest OS

Contributions are welcome from both musicians and developers, whether you build cartridges by hand or with an AI coding agent.

## Adding a new cartridge (beat pack or challenge)

1. Copy `cartridges/01-day-one-beats/` as a template into `cartridges/<your-pack-slug>/`.
2. Edit `cartridge.json` following `schemas/cartridge.schema.json`:
   - Pad numbering in JSON is 0-based (`0` = bottom-left Pad 1, `15` = top-right Pad 16).
   - Keep default row roles consistent when possible: Row 1 (`0-3`) Cyan kicks/bass, Row 2 (`4-7`) Amber snares/claps, Row 3 (`8-11`) Magenta hats/percussion, Row 4 (`12-15`) Lime chords/FX.
   - Include a `synth_fallback` on every kit pad so the cartridge stays playable even before WAV files finish loading.
3. Only include royalty-free, open-licensed WAV samples (`CC0-1.0`, `MIT`, `CC-BY-4.0`, or `CC-BY-SA-4.0`) and document their source in `LICENSE.txt`. Keep WAVs short (one-shots under 1 MB each, full kit under 5 MB).
4. Validate your cartridge:
   ```bash
   python3 tools/lint_cartridge.py cartridges/<your-pack-slug>
   ```
5. Playtest it in the Browser Simulator (`python3 tools/build.py serve` -> `http://127.0.0.1:8080/web/`).

## Contributing engine code

1. Keep `src/core/` free of OS APIs, dynamic memory allocations, exceptions, and RTTI.
2. Add or update tests in `tests/test_core.cpp`.
3. Run `python3 tools/build.py all` and make sure native tests, WASM, and ARM64 builds all pass cleanly.
