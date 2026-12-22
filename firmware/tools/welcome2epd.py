#!/usr/bin/env python3
"""Turn an 800 x 480 picture into a header the firmware can draw full-screen.

    python3 firmware/tools/welcome2epd.py welcome.png firmware/cruise_board/welcome_art.h
    python3 firmware/tools/welcome2epd.py guide.png firmware/cruise_board/guide_art.h GUIDE_ART

The optional third argument is the array name (default WELCOME_ART).

Every pixel is snapped to the nearest of the screen's four colours
(black, white, yellow, red). No dithering: draw with flat colours.
A preview of what the screen will show is saved next to the output
(welcome_art_preview.png) so you can check nothing turned the wrong colour.

Needs: pip install pillow
"""
import os
import sys

from PIL import Image

W, H = 800, 480
# screen codes: 0 black, 1 white, 2 yellow, 3 red
PALETTE = [(0, 0, 0), (255, 255, 255), (255, 255, 0), (255, 0, 0)]
SHOW = [(20, 20, 20), (235, 233, 225), (232, 190, 30), (190, 40, 35)]   # how the panel looks


def nearest(rgb):
    r, g, b = rgb
    return min(range(4), key=lambda i: (r - PALETTE[i][0]) ** 2 + (g - PALETTE[i][1]) ** 2
               + (b - PALETTE[i][2]) ** 2)


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    src, out = sys.argv[1], sys.argv[2]
    name = sys.argv[3] if len(sys.argv) > 3 else "WELCOME_ART"
    img = Image.open(src)
    if img.mode in ("RGBA", "LA") or "transparency" in img.info:
        bg = Image.new("RGB", img.size, (255, 255, 255))      # transparent = white
        bg.paste(img.convert("RGBA"), mask=img.convert("RGBA").split()[3])
        img = bg
    img = img.convert("RGB")
    if img.size != (W, H):
        print(f"note: picture is {img.size[0]} x {img.size[1]}, scaling to {W} x {H}")
        img = img.resize((W, H), Image.LANCZOS)

    px = img.load()
    cache = {}
    codes = [[0] * W for _ in range(H)]
    counts = [0, 0, 0, 0]
    for y in range(H):
        for x in range(W):
            c = px[x, y]
            k = cache.get(c)
            if k is None:
                k = cache[c] = nearest(c)
            codes[y][x] = k
            counts[k] += 1

    data = bytearray()
    for y in range(H):
        for x in range(0, W, 4):
            v = 0
            for i in range(4):
                v |= codes[y][x + i] << (6 - 2 * i)
            data.append(v)

    with open(out, "w") as f:
        f.write(f"// Full-screen artwork, {W} x {H}, made by tools/welcome2epd.py from "
                f"{os.path.basename(src)}\n")
        f.write("// 4 pixels per byte, first pixel in the top bits: 0 black, 1 white, 2 yellow, 3 red\n")
        f.write("#pragma once\n#include <stdint.h>\n")
        f.write("#ifndef PROGMEM\n#define PROGMEM\n#endif\n")
        f.write(f"#define {name}_W {W}\n#define {name}_H {H}\n")
        f.write(f"static const uint8_t {name}[] PROGMEM = {{\n")
        for i in range(0, len(data), 20):
            f.write("  " + ",".join(f"0x{b:02x}" for b in data[i:i + 20]) + ",\n")
        f.write("};\n")

    prev = Image.new("RGB", (W, H))
    pp = prev.load()
    for y in range(H):
        for x in range(W):
            pp[x, y] = SHOW[codes[y][x]]
    prev_path = os.path.splitext(os.path.abspath(out))[0] + "_preview.png"
    prev.save(prev_path)

    total = W * H
    names = ["black", "white", "yellow", "red"]
    print(f"wrote {out} ({len(data):,} bytes)")
    print("colours: " + ", ".join(f"{n} {100 * c / total:.1f}%" for n, c in zip(names, counts)))
    print(f"preview: {prev_path}")


if __name__ == "__main__":
    main()
