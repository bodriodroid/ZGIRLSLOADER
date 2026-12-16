#!/usr/bin/env python3
"""Kotlin SDK vs. the game's own C++ DDS decoder.

    python3 sdk/tools/crosscheck.py <zgirls-sdk.jar> <zdroid_dds> <work dir>

Makes pictures with Pillow, turns them into .dds with the jar (`dds`, `convert --to dds`, `stage`), decodes the .dds with the game's
src/core/dds.cpp (zdroid_dds) and compares with the original picture.  Synthetic pictures only: no game data is involved.
"""
import math
import os
import subprocess
import sys

from PIL import Image, ImageDraw


def picture(w, h, alpha):
    img = Image.new("RGBA", (w, h))
    px = img.load()
    for y in range(h):
        for x in range(w):
            px[x, y] = ((x * 255) // max(1, w - 1), (y * 255) // max(1, h - 1), ((x + y) * 3) % 256, 255)
    d = ImageDraw.Draw(img)
    d.ellipse((w // 5, h // 5, w * 4 // 5, h * 4 // 5), fill=(200, 40, 60, 255), outline=(255, 255, 255, 255), width=3)
    d.rectangle((4, 4, w // 4, h // 4), fill=(20, 120, 220, 255))
    if alpha:
        for y in range(h // 2, h):
            for x in range(w // 2, w):
                r, g, b, _ = px[x, y]
                px[x, y] = (r, g, b, 0 if (x // 8 + y // 8) % 2 else 255)
    return img


def psnr(a, b, opaque_only):
    pa, pb = a.convert("RGBA").load(), b.convert("RGBA").load()
    w, h = a.size
    se, n = 0.0, 0
    for y in range(h):
        for x in range(w):
            p, q = pa[x, y], pb[x, y]
            if opaque_only and p[3] < 128:
                continue
            for c in range(3 if opaque_only else 4):
                se += (p[c] - q[c]) ** 2
                n += 1
    if se == 0:
        return 99.0
    return 10 * math.log10(255.0 * 255.0 / (se / n))


def run(*cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("FAILED: %s\n%s%s" % (" ".join(cmd), r.stdout, r.stderr))
    return r.stdout


def main():
    jar, dds_tool, work = sys.argv[1:4]
    os.makedirs(work, exist_ok=True)
    bad = 0

    def check(name, src, dds, minimum, opaque_only=False):
        nonlocal bad
        out = dds + ".png"
        run(dds_tool, dds, out)
        back = Image.open(out)
        if back.size != src.size:
            print("%-34s decoded %dx%d, expected %dx%d  FAIL" % (name, back.size[0], back.size[1], src.size[0], src.size[1]))
            bad += 1
            return
        value = psnr(src, back, opaque_only)
        ok = value >= minimum
        print("%-34s PSNR %5.1f dB  (>= %.0f)  %s" % (name, value, minimum, "ok" if ok else "FAIL"))
        bad += 0 if ok else 1

    for fmt, alpha, minimum in (("dxt5", True, 35.0), ("dxt1", False, 33.0), ("bgra8", True, 90.0)):
        src = picture(160, 96, alpha)
        png = os.path.join(work, "pic_%s.png" % fmt)
        src.save(png)
        dds = os.path.join(work, "pic_%s.dds" % fmt)
        run("java", "-jar", jar, "dds", png, dds, "--format", fmt)
        check("dds --format " + fmt, src, dds, minimum, opaque_only=(fmt == "dxt1"))

    # odd sizes (not multiples of 4) and the `convert` command with a folder
    src = picture(51, 37, True)
    folder = os.path.join(work, "tree", "sub")
    os.makedirs(folder, exist_ok=True)
    src.save(os.path.join(folder, "odd.png"))
    run("java", "-jar", jar, "convert", os.path.join(work, "tree"), "--to", "dds", "--out", os.path.join(work, "tree_out"), "--format", "dxt5")
    check("convert folder (51x37, dxt5)", src, os.path.join(work, "tree_out", "sub", "odd.dds"), 32.0)

    # a stage: the backdrop of the stage folder must be readable by the game's decoder
    bg = picture(640, 360, False)
    bg_png = os.path.join(work, "bg.png")
    bg.save(bg_png)
    stages = os.path.join(work, "stages")
    # the backdrop is stage size / divisor: a 640x360 stage (the smallest the SDK makes) with divisor 1 keeps the picture's own size, so the pixels can be compared
    run("java", "-jar", jar, "stage", "ci_arena", "--background", bg_png, "--name", "CI Arena", "--out", stages,
        "--width", "640", "--height", "360", "--divisor", "1", "--start1", "200", "--start2", "440", "--fit", "stretch")
    lvl = open(os.path.join(stages, "ci_arena", "ci_arena.lvl"), encoding="utf-8").read()
    if "2D stages/textures/2D/ci_arena_bg.dds" not in lvl:
        sys.exit("the .lvl does not point at the backdrop:\n" + lvl)
    check("stage backdrop", bg, os.path.join(stages, "ci_arena", "stages", "textures", "2D", "ci_arena_bg.dds"), 34.0)

    sys.exit(1 if bad else 0)


main()
