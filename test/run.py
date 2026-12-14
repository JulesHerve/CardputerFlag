#!/usr/bin/env python3
"""Builds lib/core for this computer and runs test_core.cpp against the app's own answers.

    python test/run.py       # needs Node 22.15+, a C++ compiler and sd/fh
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
from app_repo import require_app

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / ".build"
CORE = ROOT / "lib" / "core"
VCVARS = [Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio" / v / e /
          "VC/Auxiliary/Build/vcvars64.bat" for v in ("2022", "2019") for e in ("BuildTools", "Community")]


def main():
    os.environ["FLAGAPP"] = str(require_app())
    BUILD.mkdir(exist_ok=True)
    sources = [HERE / "test_core.cpp", *sorted(CORE.glob("*.cpp"))]
    exe = BUILD / ("test_core.exe" if os.name == "nt" else "test_core")
    compiler = shutil.which("g++") or shutil.which("clang++")
    if compiler:
        command = [compiler, "-std=c++17", "-O2", "-Wall", f"-I{CORE}", *map(str, sources), "-o", str(exe)]
        subprocess.run(command, check=True)
    else:
        vcvars = next((p for p in VCVARS if p.is_file()), None)
        if not vcvars:
            sys.exit("No C++ compiler found (g++, clang++ or MSVC)")
        script = BUILD / "build.bat"
        files = " ".join(f'"{s}"' for s in sources)
        script.write_text(f'@call "{vcvars}" >nul\n@cl /nologo /std:c++17 /EHsc /O2 /W3 /utf-8 /I"{CORE}" {files} '
                          f'/Fe:"{exe}" /Fo:"{BUILD}\\\\" \n', encoding="utf-8")
        subprocess.run(["cmd", "/c", str(script)], check=True)

    vectors = BUILD / "vectors.txt"
    subprocess.run(["node", "--experimental-transform-types", "--disable-warning=ExperimentalWarning",
                    str(HERE / "gen_vectors.mjs"), str(vectors)], check=True, stderr=subprocess.DEVNULL)
    sys.exit(subprocess.run([str(exe), str(vectors), str(ROOT / "sd" / "fh")]).returncode)


if __name__ == "__main__":
    main()
