#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Draw CLEPSYDRA's boot logo and pack it into a small RGB565 run-length bitmap: assets/clepsydra-boot.png
(240 x 240), assets/logo.png (480 x 480) and firmware/gen/clepsydra_boot_logo.h (what the firmware draws).

The logo: a clay water clock, and the drops falling from the hole in its foot. They fall as one stream, then fork
into two, then four, then scatter: the fig tree of the dripping tap (the logistic map's bifurcation diagram), drawn
in drops."""

import math
from itertools import groupby
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

root = Path(__file__).resolve().parent.parent
S = 4                                   # drawn 4x larger, then shrunk: smooth edges
BG = (8, 14, 20)                        # the firmware's C_BG
WATER = (98, 202, 224)                  # C_WATER: time, the drops
CLAY = (222, 128, 86)                   # C_CLAY: the drums, the pot
CLAY_DARK = (150, 80, 52)
KEY = (236, 232, 222)


def mix(c, a):
    return tuple(round(BG[i] + (c[i] - BG[i]) * a) for i in range(3))


img = Image.new("RGB", (240 * S, 240 * S), BG)
d = ImageDraw.Draw(img)

# --- the pot: a wide clay bowl on a foot, its rim and the water line in it
cx, top = 120, 22
rim_w, body_h = 46, 30
pot = []
for i in range(41):
    t = i / 40
    a = math.pi * t
    x = cx - rim_w * math.cos(a)
    y = top + 4 + body_h * math.sin(a) ** 0.85
    pot.append((x * S, y * S))
d.polygon(pot, fill=CLAY)
d.ellipse([(cx - rim_w) * S, (top - 3) * S, (cx + rim_w) * S, (top + 9) * S], fill=CLAY_DARK)   # the mouth
d.ellipse([(cx - rim_w + 4) * S, (top - 0.5) * S, (cx + rim_w - 4) * S, (top + 7) * S], fill=mix(WATER, 0.55))   # water
for k in range(3):                      # the marks of the hours on its side
    y = top + 14 + k * 5
    d.line([(cx - 30 + k * 4) * S, y * S, (cx - 24 + k * 4) * S, y * S], fill=CLAY_DARK, width=1 * S)
foot = top + 4 + body_h
d.rectangle([(cx - 7) * S, (foot - 2) * S, (cx + 7) * S, (foot + 3) * S], fill=CLAY)

# --- the drops: the bifurcation diagram, as drops on their way down
def drop(x, y, r, c):
    d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=c)
    d.polygon([((x - r * 0.72) * S, (y - r * 0.6) * S), ((x + r * 0.72) * S, (y - r * 0.6) * S), (x * S, (y - r * 2.1) * S)], fill=c)


y0, y1 = foot + 12, 158
rows = 14
POOL = 64                               # the drops stay inside the outer ring of the pool (70)
cloud = []
for i in range(rows):
    t = i / (rows - 1)
    y = y0 + (y1 - y0) * t
    r_val = 2.9 + 1.08 * t ** 1.15      # FLOW grows as they fall
    x = 0.3
    for _ in range(800):
        x = r_val * x * (1 - x)
    seen = []
    for _ in range(64):
        x = r_val * x * (1 - x)
        if all(abs(x - s) > 0.035 for s in seen):
            seen.append(x)
    seen = sorted(seen)
    if len(seen) > 9:
        seen = [seen[round(j * (len(seen) - 1) / 8)] for j in range(9)]
    cloud.append((t, y, seen))
# the first drop (the single stream) right under the pot's hole; the widest left and right drops the same distance
# from it, inside the pool
s0 = cloud[0][2][0]
lo = min(v for _, _, seen in cloud for v in seen)
hi = max(v for _, _, seen in cloud for v in seen)
for t, y, seen in cloud:
    size = 3.2 - 1.5 * t
    for v in seen:
        px = cx + ((v - s0) / (s0 - lo) * POOL if v < s0 else (v - s0) / (hi - s0) * POOL)
        a = 1.0 if len(seen) < 9 else 0.75
        drop(px, y, size, mix(WATER, a))

# --- the pool they fall into
for k, (w, a) in enumerate([(70, 0.55), (48, 0.35), (26, 0.22)]):
    d.ellipse([(cx - w) * S, (165 - w / 9 - 2) * S, (cx + w) * S, (165 + w / 9 + 2) * S], outline=mix(WATER, a), width=1 * S)

# --- the name, spaced
font = ImageFont.truetype(str(root / "assets/fonts/IBMPlexMono-Medium.ttf"), 19 * S)
text = "CLEPSYDRA"
gap = 5 * S
widths = [d.textlength(ch, font=font) for ch in text]
total = sum(widths) + gap * (len(text) - 1)
x = (240 * S - total) / 2
for ch, w in zip(text, widths):
    d.text((x, 178 * S), ch, font=font, fill=KEY)
    x += w + gap

image = img.resize((240, 240), Image.LANCZOS)
image = image.quantize(colors=28, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert("RGB")
image.save(root / "assets/clepsydra-boot.png")
image.resize((480, 480), Image.NEAREST).save(root / "assets/logo.png")

background = Image.new("RGB", image.size, image.getpixel((0, 0)))
left, top_, right, bottom = ImageChops.difference(image, background).getbbox()


def rgb565(pixel):
    red, green, blue = pixel
    return ((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3)


pixels = map(rgb565, image.crop((left, top_, right, bottom)).get_flattened_data())
runs = []
for colour, group in groupby(pixels):
    n = sum(1 for _ in group)
    while n > 65535:
        runs.append((65535, colour))
        n -= 65535
    runs.append((n, colour))
lines = []
for start in range(0, len(runs), 6):
    lines.append("    " + ", ".join(f"{count}, 0x{colour:04x}" for count, colour in runs[start:start + 6]) + ",")
header = (
    "/* Generated by tools/gen_boot_logo.py (assets/clepsydra-boot.png). */\n"
    f"#define BOOT_LOGO_X {left}u\n"
    f"#define BOOT_LOGO_Y {top_}u\n"
    f"#define BOOT_LOGO_WIDTH {right - left}u\n"
    f"#define BOOT_LOGO_HEIGHT {bottom - top_}u\n"
    "static const uint16_t boot_logo_runs[] = {\n"
    + "\n".join(lines) + "\n};\n"
)
(root / "firmware/gen/clepsydra_boot_logo.h").write_text(header)
print(f"{len(runs)} runs, box {left},{top_} {right - left}x{bottom - top_}")
