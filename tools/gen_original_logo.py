#!/usr/bin/env python3
"""gen_original_logo.py <picture.png> - the loader's "Original" logo: the heart of the game's .exe.

The picture (a heart and a skull, red and black; transparent or on a wall) is cut down to the heart alone - the largest connected red shape
and its dark outline - and written as everything the app needs:

  android/branding/original/heart.png                  the heart, cut out, full size (the source of the rest)
  android/app/src/main/res/...ic_launcher_original*    the launcher icon of the "Original" alias (adaptive + legacy, square and round)
  src/app/original_logo.h                              the heart packed for the start-up screen of Original Mode (base64 PNG)

Run it again with another picture to change the logo.  Needs Pillow and numpy.
"""
import base64
import io
import sys
from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
BG = (13, 13, 15)          # launcher background (colors.xml: ic_original_background)
DENSITY = {"mdpi": 48, "hdpi": 72, "xhdpi": 96, "xxhdpi": 144, "xxxhdpi": 192}


def cut_heart(im: Image.Image) -> Image.Image:
    a = np.asarray(im.convert("RGBA")).astype(int)
    h, w = a.shape[:2]
    r, g, b, al = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    red = (r - np.maximum(g, b))
    has_alpha = (al < 250).sum() * 100 > al.size
    core = (red > 70) & (al > 128)
    lab = np.zeros((h, w), np.int32)
    best, best_n, n = 0, 0, 0
    for y in range(h):
        for x in range(w):
            if core[y, x] and not lab[y, x]:
                n += 1
                q = deque([(y, x)])
                lab[y, x] = n
                c = 0
                while q:
                    cy, cx = q.popleft()
                    c += 1
                    for dy in (-1, 0, 1):
                        for dx in (-1, 0, 1):
                            ny, nx = cy + dy, cx + dx
                            if 0 <= ny < h and 0 <= nx < w and core[ny, nx] and not lab[ny, nx]:
                                lab[ny, nx] = n
                                q.append((ny, nx))
                if c > best_n:
                    best, best_n = n, c
    if best_n < 64:
        sys.exit("no red shape found in the picture")
    mask = lab == best
    ys, xs = np.nonzero(mask)
    rad = max(4, max(xs.max() - xs.min(), ys.max() - ys.min()) // 24)
    keep = Image.fromarray((mask * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(2 * rad + 1))
    keep = np.asarray(keep) > 0
    if has_alpha:
        alpha = np.where(keep, al, 0)
    else:
        alpha = np.clip((red - 30) * 255 // 60, 0, 255)
        alpha = np.where(mask, 255, np.where(keep, alpha, 0))
    out = np.dstack([a[..., 0], a[..., 1], a[..., 2], alpha]).astype(np.uint8)
    img = Image.fromarray(out, "RGBA")
    box = img.getchannel("A").point(lambda v: 255 if v > 8 else 0).getbbox()
    pad = 2
    return img.crop((max(0, box[0] - pad), max(0, box[1] - pad), min(w, box[2] + pad), min(h, box[3] + pad)))


def fit(heart: Image.Image, side: int, frac: float) -> Image.Image:
    """The heart scaled to fit a frac*side square, centred on a transparent side x side canvas."""
    box = int(side * frac)
    k = min(box / heart.width, box / heart.height)
    sm = heart.resize((max(1, round(heart.width * k)), max(1, round(heart.height * k))), Image.LANCZOS)
    c = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    c.alpha_composite(sm, ((side - sm.width) // 2, (side - sm.height) // 2))
    return c


def legacy(heart: Image.Image, side: int, round_: bool) -> Image.Image:
    ss = 4   # drawn 4x bigger and shrunk: smooth corners
    big = side * ss
    plate = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(plate)
    if round_:
        d.ellipse((0, 0, big - 1, big - 1), fill=BG + (255,))
    else:
        d.rounded_rectangle((0, 0, big - 1, big - 1), radius=int(big * 0.22), fill=BG + (255,))
    plate.alpha_composite(fit(heart, big, 0.56 if round_ else 0.62))
    return plate.resize((side, side), Image.LANCZOS)


def main() -> None:
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    heart = cut_heart(Image.open(sys.argv[1]))
    print("heart:", heart.size)
    (ROOT / "android/branding/original").mkdir(parents=True, exist_ok=True)
    heart.save(ROOT / "android/branding/original/heart.png", optimize=True)

    res = ROOT / "android/app/src/main/res"
    (res / "drawable-nodpi").mkdir(parents=True, exist_ok=True)
    fit(heart, 432, 0.58).save(res / "drawable-nodpi/ic_original_foreground.png", optimize=True)   # adaptive: 108dp canvas, 66dp safe zone
    for dens, px in DENSITY.items():
        d = res / f"mipmap-{dens}"
        d.mkdir(parents=True, exist_ok=True)
        legacy(heart, px, False).save(d / "ic_launcher_original.png", optimize=True)
        legacy(heart, px, True).save(d / "ic_launcher_original_round.png", optimize=True)

    # the start-up screen: a smaller heart, packed as base64 text (the app decodes the PNG)
    sm = heart.copy()
    sm.thumbnail((256, 256), Image.LANCZOS)
    buf = io.BytesIO()
    sm.save(buf, "PNG", optimize=True)
    b64 = base64.b64encode(buf.getvalue()).decode()
    lines = [b64[i:i + 120] for i in range(0, len(b64), 120)]
    body = "\n".join(f'    "{ln}"' for ln in lines)
    (ROOT / "src/app/original_logo.h").write_text(
        "// original_logo.h - GENERATED by tools/gen_original_logo.py: the heart of the game's .exe, as a base64 PNG (the start-up screen of Original Mode).\n"
        "#pragma once\n\nnamespace zengine {\nnamespace originallogo {\n"
        f"inline constexpr int kW = {sm.width}, kH = {sm.height};\n"
        f"inline constexpr char kHeartPngB64[] =\n{body};\n"
        "}  // namespace originallogo\n}  // namespace zengine\n"
    )
    print("png bytes:", len(buf.getvalue()))


if __name__ == "__main__":
    main()
