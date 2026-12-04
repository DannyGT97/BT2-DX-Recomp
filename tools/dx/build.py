"""Builds the three programs (Release) and copies them next to this checkout's data folder, where the game is run.

    python tools/dx/build.py

The build goes on in build/probe (configured as in docs/guides/BUILDING.md, plus the DX notes in README-DX.md); the programs
are then copied to the project folder, replacing the ones there. The copy is refused while the game runs.
"""
import glob
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ("bt2-entry-probe.exe", "bt2-game.exe", "bt2-launcher.exe")


def main():
    # Visual Studio's own CMake (a generator for the installed Visual Studio), when there is one.
    for found in glob.glob(r"C:\Program Files\Microsoft Visual Studio\*\*\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"):
        os.environ["PATH"] = found + os.pathsep + os.environ["PATH"]
    running = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
    if any(name.lower() in running for name in PROGRAMS):
        sys.exit("The game is running: close it first (Windows cannot replace a running program).")
    subprocess.run([sys.executable, str(ROOT / "tools/build/msvc.py"), "cmake", "--build", str(ROOT / "build/probe"), "--config", "Release",
                    "--target", "bt2-entry-probe", "bt2-game", "bt2-launcher"], cwd=ROOT, check=True)
    for name in PROGRAMS:
        shutil.copy2(ROOT / "build/probe/Release" / name, ROOT / name)
    print("Built and copied to", ROOT)


if __name__ == "__main__":
    main()
