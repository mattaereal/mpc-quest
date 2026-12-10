#!/usr/bin/env python3
"""Build helper for MPC Quest OS (tests, Browser Simulator WASM, and MPC 1.4.0.8 ARM64)."""

import http.server
import os
import shutil
import socketserver
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = "0.6.0"

CORE_SRCS = [
    ROOT / "src/core/audio.cpp",
    ROOT / "src/core/cartridge.cpp",
    ROOT / "src/core/renderer.cpp",
    ROOT / "src/core/engine.cpp",
    ROOT / "src/core/exporter.cpp",
]

MPC_SRCS = [
    ROOT / "src/platform/mpc_ac50/drm_display.cpp",
    ROOT / "src/platform/mpc_ac50/alsa_audio.cpp",
    ROOT / "src/platform/mpc_ac50/midi_surface.cpp",
    ROOT / "src/platform/mpc_ac50/main.cpp",
]

WEB_SRCS = [
    ROOT / "src/platform/web/wasm_api.cpp",
]


def find_zig_cmd() -> list[str]:
    zig = shutil.which("zig")
    if zig:
        return [zig]
    # Check local sibling SDK zigenv if present
    candidates = [
        ROOT.parent / "mpc-plugin-builder-sdk/.sdk-tools/zigenv/bin/python",
    ]
    for py in candidates:
        if py.is_file():
            return [str(py), "-m", "ziglang"]
    raise SystemExit("Error: zig not found in PATH. Install Zig (or pip install ziglang).")


def run(cmd: list[str], cwd: Path = ROOT) -> None:
    print("+", " ".join(str(c) for c in cmd))
    subprocess.run([str(c) for c in cmd], cwd=cwd, check=True)


def build_test() -> None:
    out_dir = ROOT / "build"
    out_dir.mkdir(exist_ok=True)
    bin_path = out_dir / "test_core"
    zig = find_zig_cmd()
    run(
        zig
        + [
            "c++",
            "-std=c++17",
            "-O2",
            "-Wall",
            "-Wextra",
            "-fno-exceptions",
            "-fno-rtti",
            "-o",
            str(bin_path),
            *[str(s) for s in CORE_SRCS],
            str(ROOT / "tests/test_core.cpp"),
            "-lm",
        ]
    )
    run([str(bin_path)])
    run([sys.executable, str(ROOT / "tools/lint_cartridge.py")])


def build_web() -> None:
    zig = find_zig_cmd()
    wasm_out = ROOT / "web/mpc_quest.wasm"
    run(
        zig
        + [
            "c++",
            "-target",
            "wasm32-freestanding",
            "-std=c++17",
            "-O2",
            "-Wall",
            "-Wextra",
            "-fno-exceptions",
            "-fno-rtti",
            "-fno-threadsafe-statics",
            "-fvisibility=hidden",
            "-Wl,--no-entry",
            "-Wl,--export-dynamic",
            "-Wl,--strip-all",
            "-Wl,--initial-memory=16777216",
            "-o",
            str(wasm_out),
            *[str(s) for s in CORE_SRCS],
            *[str(s) for s in WEB_SRCS],
        ]
    )
    print(f"Built Browser Simulator WASM: {wasm_out} ({wasm_out.stat().st_size / 1024:.1f} KB)")


def is_hidden_rel(rel: Path) -> bool:
    return any(part.startswith(".") for part in rel.parts)


def package_sd_zip(bin_out: Path) -> Path:
    """Create SD-card ready ZIP archive (supports standalone 1.4.0.8 & MP Selector Standard v1)."""
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    zip_path = dist / f"MPC-Quest-v{VERSION}-mpc14.zip"
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.write(ROOT / "packaging/autorun.sh", "autorun.sh")
        zf.write(ROOT / "packaging/autorun/mpselector.txt", "autorun/mpselector.txt")
        zf.write(ROOT / "packaging/autorun/start.sh", "autorun/start.sh")
        if (ROOT / "packaging/autorun/cover.rgb565").is_file():
            zf.write(ROOT / "packaging/autorun/cover.rgb565", "autorun/cover.rgb565")
        zf.write(bin_out, "autorun/mpc-quest")

        # Bundle index.json and all cartridge subdirectories under MPC-Quest/cartridges/
        cart_root = ROOT / "cartridges"
        index_json = cart_root / "index.json"
        if index_json.is_file():
            zf.write(index_json, "MPC-Quest/cartridges/index.json")

        for cart_dir in sorted(cart_root.iterdir()):
            if not cart_dir.is_dir() or cart_dir.name.startswith("."):
                continue
            for p in sorted(cart_dir.rglob("*")):
                if p.is_file():
                    rel = p.relative_to(cart_root)
                    if not is_hidden_rel(rel):
                        zf.write(p, f"MPC-Quest/cartridges/{rel.as_posix()}")

    print(f"Packaged SD card release: {zip_path} ({zip_path.stat().st_size / 1024:.1f} KB)")
    return zip_path


def build_mpc() -> None:
    zig = find_zig_cmd()
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    bin_out = dist / "mpc-quest"
    run(
        zig
        + [
            "c++",
            "-target",
            "aarch64-linux-gnu.2.31",
            "-mcpu=cortex_a55",
            "-std=c++17",
            "-O2",
            "-Wall",
            "-Wextra",
            "-fno-exceptions",
            "-fno-rtti",
            "-s",
            "-o",
            str(bin_out),
            *[str(s) for s in CORE_SRCS],
            *[str(s) for s in MPC_SRCS],
            "-lpthread",
            "-ldl",
        ]
    )
    print(f"Built MPC Sample ARM64 binary: {bin_out} ({bin_out.stat().st_size / 1024:.1f} KB)")
    package_sd_zip(bin_out)


def serve_web(port: int = 8080) -> None:
    os.chdir(ROOT)
    handler = http.server.SimpleHTTPRequestHandler
    with socketserver.TCPServer(("127.0.0.1", port), handler) as httpd:
        print(f"Serving MPC Quest Browser Simulator at http://127.0.0.1:{port}/web/")
        print("Press Ctrl+C to stop.")
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass


def main() -> int:
    cmd = sys.argv[1] if len(sys.argv) > 1 else "all"
    if cmd == "test":
        build_test()
    elif cmd == "web":
        build_web()
    elif cmd == "mpc":
        build_mpc()
    elif cmd == "all":
        build_test()
        build_web()
        build_mpc()
    elif cmd == "serve":
        if not (ROOT / "web/mpc_quest.wasm").is_file():
            build_web()
        serve_web(int(sys.argv[2]) if len(sys.argv) > 2 else 8080)
    else:
        print(f"Usage: {sys.argv[0]} [all|test|web|mpc|serve [port]]")
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
