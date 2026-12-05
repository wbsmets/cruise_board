#!/usr/bin/env python3
"""
Convert two logo images into firmware/cruise_board/logos.h for the e-paper header.

  pip install pillow
  python firmware/tools/logo2epd.py left.png right.png
  python firmware/tools/logo2epd.py left.png right.png --dither    # for photos/gradients

Each logo is cropped to its content, scaled to fit 80 x 80, centred on white, and mapped to the panel's
four colours (black, white, yellow, red). Transparent areas become white.
A preview PNG is written next to logos.h so you can check the result.
"""
import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageFilter

SIZE = 80
PALETTE = [(0, 0, 0), (255, 255, 255), (230, 190, 0), (200, 30, 30)]  # index = panel code
OUT = Path(__file__).resolve().parent.parent / "cruise_board" / "logos.h"


def trim(im: Image.Image, pad: int = 1) -> Image.Image:
    """Crop away the white margin around the artwork."""
    diff = ImageChops.difference(im, Image.new("RGB", im.size, (255, 255, 255))).convert("L")
    box = diff.point(lambda v: 255 if v > 24 else 0).getbbox()
    if not box:
        return im
    l, t, r, b = box
    return im.crop((max(0, l - pad), max(0, t - pad), min(im.width, r + pad), min(im.height, b + pad)))


def _scale2x(g: list[list[int]]) -> list[list[int]]:
    """Scale2x/EPX: doubles a pixel-art mask, rounding off stair-steps while
    keeping one-pixel lines (antennae) and gaps intact."""
    h, w = len(g), len(g[0])
    out = [[0] * (w * 2) for _ in range(h * 2)]
    get = lambda y, x: g[y][x] if 0 <= y < h and 0 <= x < w else 0
    for y in range(h):
        for x in range(w):
            P, A, B, C, D = g[y][x], get(y - 1, x), get(y, x + 1), get(y, x - 1), get(y + 1, x)
            out[2 * y][2 * x] = A if (C == A and C != D and A != B) else P
            out[2 * y][2 * x + 1] = B if (A == B and A != C and B != D) else P
            out[2 * y + 1][2 * x] = C if (D == C and D != B and C != A) else P
            out[2 * y + 1][2 * x + 1] = D if (B == D and B != A and D != C) else P
    return out


def smooth_silhouette(im: Image.Image, ink_threshold: int = 185) -> Image.Image:
    """Redraw a small pixelated one-colour icon (e.g. a 32 px favicon) as a
    smooth shape in its main colour, sized to fill the logo slot."""
    lum = im.convert("L")
    w, h = lum.size
    px = list(im.convert("RGB").get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata())
    lv = list(lum.get_flattened_data() if hasattr(lum, "get_flattened_data") else lum.getdata())
    ink_px = [p for p, l in zip(px, lv) if l < 150]
    if not ink_px:
        return im
    ink = max(set(ink_px), key=ink_px.count)
    g = [[1 if lv[y * w + x] < ink_threshold else 0 for x in range(w)] for y in range(h)]
    for _ in range(2):
        g = _scale2x(g)
    mask = Image.new("L", (len(g[0]), len(g)))
    mask.putdata([255 if v else 0 for row in g for v in row])
    mask = mask.resize((mask.width * 2, mask.height * 2), Image.LANCZOS)
    sc = min(SIZE / mask.width, SIZE / mask.height)
    mask = mask.resize((round(mask.width * sc), round(mask.height * sc)), Image.LANCZOS)
    mask = mask.point(lambda v: 255 if v > 110 else 0)
    out = Image.new("RGB", mask.size, (255, 255, 255))
    out.paste(Image.new("RGB", mask.size, ink), mask=mask)
    return out


def load(path: str, smooth: bool = False) -> Image.Image:
    im = Image.open(path).convert("RGBA")
    bg = Image.new("RGBA", im.size, (255, 255, 255, 255))
    im = trim(Image.alpha_composite(bg, im).convert("RGB"))
    if smooth:
        im = smooth_silhouette(im)
    elif im.width <= SIZE // 2 and im.height <= SIZE // 2:
        # small source (e.g. a 32 px favicon): enlarge by a whole number with no
        # smoothing, so pixel edges stay crisp instead of blurring
        k = SIZE // max(im.width, im.height)
        im = im.resize((im.width * k, im.height * k), Image.NEAREST)
    im.thumbnail((SIZE, SIZE), Image.LANCZOS)
    canvas = Image.new("RGB", (SIZE, SIZE), (255, 255, 255))
    canvas.paste(im, ((SIZE - im.width) // 2, (SIZE - im.height) // 2))
    return canvas


def _quantize_to(im: Image.Image, allowed: list[int], dither: bool) -> list[int]:
    cols = [PALETTE[i] for i in allowed]
    pal = Image.new("P", (1, 1))
    pal.putpalette(sum(cols, ()) + cols[0] * (256 - len(cols)))
    q = im.quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG if dither else Image.Dither.NONE)
    data = q.get_flattened_data() if hasattr(q, "get_flattened_data") else q.getdata()
    return [allowed[min(p, len(allowed) - 1)] for p in data]


def quantize(im: Image.Image, dither: bool, darken: int | None = None) -> list[int]:
    """Map to panel colours. Colours used by only a few edge pixels (anti-aliasing
    specks) are dropped and those pixels re-mapped to the remaining colours.
    darken: treat anything darker than this brightness (0-255) as ink, so pale
    details survive (e.g. light-blue text that would otherwise turn white)."""
    if darken is not None:
        g = im.convert("L")
        im = Image.merge("RGB", [g.point(lambda v: 0 if v < darken else 255)] * 3)
    allowed = [0, 1, 2, 3]
    px = _quantize_to(im, allowed, dither)
    ink = [p for p in px if p != 1]
    keep = [1] + [c for c in (0, 2, 3) if ink and px.count(c) >= 0.06 * len(ink)]
    if len(keep) < len(allowed):
        px = _quantize_to(im, keep, dither)
    return px


def pack(pixels: list[int]) -> bytes:
    out = bytearray()
    for y in range(SIZE):
        row = pixels[y * SIZE:(y + 1) * SIZE]
        for x in range(0, SIZE, 4):
            b = 0
            for i in range(4):
                b = (b << 2) | (row[x + i] & 3 if x + i < SIZE else 1)
            out.append(b)
    return bytes(out)


def c_array(name: str, data: bytes) -> str:
    lines = [", ".join(f"0x{b:02X}" for b in data[i:i + 18]) for i in range(0, len(data), 18)]
    return f"static const uint8_t {name}[] PROGMEM = {{\n  " + ",\n  ".join(lines) + "\n};\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("left")
    ap.add_argument("right")
    ap.add_argument("--dither", action="store_true", help="dither (photos); off is crisper for logos")
    ap.add_argument("--darken-left", type=int, help="pale details to ink (left logo), e.g. 215")
    ap.add_argument("--darken-right", type=int, help="pale details to ink (right logo), e.g. 215")
    ap.add_argument("--smooth-left", action="store_true", help="redraw a small pixelated icon as a smooth shape")
    ap.add_argument("--smooth-right", action="store_true", help="redraw a small pixelated icon as a smooth shape")
    a = ap.parse_args()

    arrays, previews = [], []
    for name, path, dk, sm in (("logo_left_data", a.left, a.darken_left, a.smooth_left),
                               ("logo_right_data", a.right, a.darken_right, a.smooth_right)):
        px = quantize(load(path, sm), a.dither, dk)
        arrays.append(c_array(name, pack(px)))
        prev = Image.new("RGB", (SIZE, SIZE))
        prev.putdata([PALETTE[p] for p in px])
        previews.append(prev.resize((SIZE * 4, SIZE * 4), Image.NEAREST))

    OUT.write_text(
        "// Generated by firmware/tools/logo2epd.py -- do not edit by hand.\n"
        "#pragma once\n#include <stdint.h>\n#ifndef PROGMEM\n#define PROGMEM\n#endif\n\n"
        f"#define LOGO_W {SIZE}\n#define LOGO_H {SIZE}\n#define LOGO_TRANSPARENT 0xFF\n\n"
        + "\n".join(arrays)
        + "\nstatic const uint8_t *const LOGO_LEFT = logo_left_data;\n"
          "static const uint8_t *const LOGO_RIGHT = logo_right_data;\n")
    sheet = Image.new("RGB", (SIZE * 8 + 16, SIZE * 4), (255, 255, 255))
    sheet.paste(previews[0], (0, 0))
    sheet.paste(previews[1], (SIZE * 4 + 16, 0))
    sheet.save(OUT.with_name("logos_preview.png"))
    print(f"wrote {OUT} and {OUT.with_name('logos_preview.png')}")


if __name__ == "__main__":
    main()
