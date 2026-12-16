#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The installer page's pictures (assets/installer/*.png), straight from the firmware's own screen: builds
tools/installer_art.c (the whole FM-1 on the host, as tests/polka_ui_test.c), plays it and films the screen, then keeps
each pleasure-mode scene (and the break's PROST!) as an animated PNG that loops every two bars, and the playing band
and the beer bottles as stills. Run after a build (it needs build/gen):

  python3 tools/gen_installer_art.py            -> assets/installer/
"""
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "installer"
FRAME_MS = 50                                      # (installer_art.c)
SCENES = ["plattler", "spin", "polka", "stammtisch", "under-table", "cow-conga", "tuba-hat", "yodeler", "waitress"]
PROST_CROP = (0, 22, 240, 124)                     # "PROST!" and the two mugs, without the play screen around them
BOTTLES_CROP = (100, 196, 240, 240)                # the five beer bottles, one full (not the cow: the meter is a surprise)


def frames(d, name, crop=None, skip=0):
    """the film's frames, the same ones in a row merged: [(image, ms)]"""
    out = []
    for f in sorted(d.glob(f"{name}-*.ppm"))[skip:]:
        im = Image.open(f).convert("RGB")
        if crop:
            im = im.crop(crop)
        if out and out[-1][0].tobytes() == im.tobytes():
            out[-1][1] += FRAME_MS
        else:
            out.append([im, FRAME_MS])
    return out


def apng(fr, path):
    ims = [im.quantize(64, dither=Image.Dither.NONE) for im, _ in fr]
    ims[0].save(path, save_all=True, append_images=ims[1:], duration=[ms for _, ms in fr], loop=0, optimize=True,
                disposal=0, blend=0)


def main():
    if not (ROOT / "build" / "gen" / "polka_art.h").exists():
        sys.exit("build/gen is missing: run ./build.sh (or tools/build.py) first")
    OUT.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        exe = tmp / "installer_art"
        inc = ["-Ibuild/gen", "-Ifirmware/hal", "-Ifirmware/bsp/chip", "-Ifirmware/bsp/boards/fm1", "-Ifirmware/src"]
        subprocess.run(["cc", "-O2", "-ffp-contract=off", "-w", *inc, "-o", str(exe), "tools/installer_art.c", "-lm"],
                       cwd=ROOT, check=True)
        shots = tmp / "shots"
        shots.mkdir()
        subprocess.run([str(exe), str(shots)], check=True)
        Image.open(shots / "band.ppm").convert("RGB").save(OUT / "band.png", optimize=True)
        Image.open(shots / "bottles.ppm").convert("RGB").crop(BOTTLES_CROP).save(OUT / "bottles.png", optimize=True)
        for s in SCENES:
            apng(frames(shots, s), OUT / f"{s}.png")
        apng(frames(shots, "prost", PROST_CROP, skip=1), OUT / "prost.png")
    for p in sorted(OUT.glob("*.png")):
        print(f"{p.relative_to(ROOT)}: {p.stat().st_size} B")


if __name__ == "__main__":
    main()
