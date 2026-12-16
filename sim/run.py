#!/usr/bin/env python3
"""Builds the app for this computer and plays a key script, saving screenshots.

    python sim/run.py <script.txt> <out-dir> [--sheet sheet.png]

Needs sd/fh (tools/export.py), a C++ compiler and Pillow.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / ".build" / "sim"
sys.path.insert(0, str(ROOT / "test"))
from run import VCVARS  # noqa: E402


def build() -> Path:
    BUILD.mkdir(parents=True, exist_ok=True)
    sources = [HERE / "sim_main.cpp", *sorted((ROOT / "lib" / "core").glob("*.cpp")),
               *sorted((ROOT / "lib" / "app").glob("*.cpp"))]
    includes = [ROOT / "lib" / "core", ROOT / "lib" / "app"]
    exe = BUILD / ("sim.exe" if os.name == "nt" else "sim")
    newest = max(p.stat().st_mtime for p in [*sources, *(f for d in includes for f in d.glob("*.h"))])
    if exe.exists() and exe.stat().st_mtime > newest:
        return exe
    compiler = shutil.which("g++") or shutil.which("clang++")
    if compiler:
        subprocess.run([compiler, "-std=c++17", "-O2", *[f"-I{i}" for i in includes], *map(str, sources), "-o", str(exe)],
                       check=True)
    else:
        vcvars = next((p for p in VCVARS if p.is_file()), None)
        if not vcvars:
            sys.exit("No C++ compiler found (g++, clang++ or MSVC)")
        script = BUILD / "build.bat"
        files = " ".join(f'"{s}"' for s in sources)
        flags = " ".join(f'/I"{i}"' for i in includes)
        script.write_text(f'@call "{vcvars}" >nul\n@cl /nologo /std:c++17 /EHsc /O2 /W3 /utf-8 /MP {flags} {files} '
                          f'/Fe:"{exe}" /Fo:"{BUILD}\\\\" \n', encoding="utf-8")
        subprocess.run(["cmd", "/c", str(script)], check=True)
    return exe


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("script", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--sheet", type=Path)
    args = parser.parse_args()
    exe = build()
    args.out.mkdir(parents=True, exist_ok=True)
    for old in args.out.glob("*.ppm"):
        old.unlink()
    result = subprocess.run([str(exe), str(ROOT / "sd" / "fh"), str(args.script), str(args.out)])
    if result.returncode:
        sys.exit(result.returncode)

    from PIL import Image, ImageDraw

    shots = sorted(args.out.glob("*.ppm"), key=lambda p: p.stat().st_mtime_ns)
    for path in shots:
        image = Image.open(path)
        image.resize((image.width * 2, image.height * 2), Image.NEAREST).save(path.with_suffix(".png"))
    if args.sheet and shots:
        rows = (len(shots) + 1) // 2
        sheet = Image.new("RGB", (2 * 640 + 30, rows * (480 + 24) + 6), "#777777")
        draw = ImageDraw.Draw(sheet)
        for i, path in enumerate(shots):
            x, y = 10 + (i % 2) * 650, 6 + (i // 2) * 504
            draw.text((x, y), path.stem, fill="white")
            image = Image.open(path)
            sheet.paste(image.resize((image.width * 2, image.height * 2), Image.NEAREST), (x, y + 16))
        sheet.save(args.sheet)
    for path in shots:
        path.unlink()


if __name__ == "__main__":
    main()
