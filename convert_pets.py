#!/usr/bin/env python3
"""Convert the pig and French bulldog reference images into TFT_eSPI RGB565 sprites.

Usage:
  python3 convert_pets.py pig.png frenchie.png skimmer_muncher/pet_sprites.h

Requires Pillow and NumPy.
"""
import sys
from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

TRANSPARENT = 0xF81F  # Magenta color key; replaced if a real pixel uses it.


def clean_pig(im):
    src = im.convert("RGB")
    a = np.array(src)
    original = a.copy()

    # Remove the badge, which overlaps the pig's right leg and foot.
    # Reconstruct the hidden right side from the nearly symmetric left side.
    badge = Image.new("L", im.size, 0)
    ImageDraw.Draw(badge).rounded_rectangle((118, 160, 207, 183), radius=9, fill=255)
    m = np.array(badge) > 0
    for y in range(159, 184):
        for x in range(117, 208):
            if m[y, x]:
                a[y, x] = original[y, 221 - x]

    out = Image.fromarray(a)
    d = ImageDraw.Draw(out)

    # Close the gap left between the mirrored foot and the original right side.
    dark = (91, 39, 43)
    shade = (235, 151, 150)
    d.polygon([(157, 159), (169, 159), (172, 162), (174, 167),
               (174, 174), (171, 180), (165, 184), (160, 181),
               (165, 175), (166, 168), (160, 163)], fill=shade)
    d.line([(169, 159), (172, 162), (174, 167), (174, 174),
            (171, 180), (166, 184)], fill=dark, width=2)

    # Restore the lower curve of the pig's curled tail.
    d.line([(181, 159), (180, 163), (177, 165), (173, 162)], fill=dark, width=2)
    d.line([(184, 159), (183, 163), (180, 166), (176, 166)], fill=dark, width=2)

    # Remove the pale ground shadow to the left and right of the feet.
    arr = np.array(out).astype(int)
    for y in range(171, 189):
        row = arr[y]
        dark = [x for x in range(40, 180) if row[x].max() < 145 and row[x, 0] - row[x, 2] < 150]
        # Use the outermost dark outline on each side of the body.
        left = [x for x in range(43, 95) if row[x].max() < 140]
        right = [x for x in range(125, 180) if row[x].max() < 140]
        if left and right:
            lo, hi = min(left), max(right)
            arr[y, :lo] = 255
            # Preserve the curled tail, which is above this region on the right.
            for x in range(hi + 1, arr.shape[1]):
                if y >= 171:
                    arr[y, x] = 255
        elif y >= 188:
            for x in range(arr.shape[1]):
                r, g, b = arr[y, x]
                if x < 45 or x > 175 or (r > 225 and g > 190):
                    arr[y, x] = 255

    out = Image.fromarray(arr.astype(np.uint8))
    # The source image cuts off the very bottom of the feet; close that edge.
    arr = np.array(out).astype(int)
    arr[188, :, :] = arr[187, :, :]
    for x in range(arr.shape[1]):
        if not np.all(arr[187, x] > 240):
            arr[188, x] = (95, 43, 43)
    out = Image.fromarray(arr.astype(np.uint8))
    return out.crop((30, 22, 198, 189))


def clean_frenchie(im):
    im = im.convert("RGB")
    d = ImageDraw.Draw(im)
    # The badge is separate from the dog. The crop below already excludes it.
    d.rectangle((200, 153, im.width - 1, im.height - 1), fill=(255, 255, 255))
    return im.crop((45, 5, 200, 170))


def extract(im):
    rgb = np.array(im).astype(int)
    h, w, _ = rgb.shape
    mn, mx = rgb.min(axis=2), rgb.max(axis=2)
    # Neutral white/light-gray background. Pig skin and dog fur are warmer.
    light = (mn >= 218) & ((mx - mn) <= 32)
    bg = np.zeros((h, w), dtype=bool)
    q = deque()

    def seed(x, y):
        if not bg[y, x] and light[y, x]:
            bg[y, x] = True
            q.append((x, y))

    for x in range(w):
        seed(x, 0)
        seed(x, h - 1)
    for y in range(h):
        seed(0, y)
        seed(w - 1, y)

    while q:
        x, y = q.popleft()
        for nx, ny in ((x-1, y), (x+1, y), (x, y-1), (x, y+1)):
            if 0 <= nx < w and 0 <= ny < h:
                seed(nx, ny)

    # Retain the largest connected component, dropping small decorative marks.
    seen = np.zeros((h, w), dtype=bool)
    largest = []
    for y in range(h):
        for x in range(w):
            if bg[y, x] or seen[y, x]:
                continue
            seen[y, x] = True
            comp = []
            q = deque([(x, y)])
            while q:
                cx, cy = q.popleft()
                comp.append((cx, cy))
                for nx in (cx-1, cx, cx+1):
                    for ny in (cy-1, cy, cy+1):
                        if 0 <= nx < w and 0 <= ny < h and not bg[ny, nx] and not seen[ny, nx]:
                            seen[ny, nx] = True
                            q.append((nx, ny))
            if len(comp) > len(largest):
                largest = comp

    mask = np.zeros((h, w), dtype=np.uint8)
    for x, y in largest:
        mask[y, x] = 255
    out = im.convert("RGBA")
    out.putalpha(Image.fromarray(mask))
    return out.crop(out.getbbox())


def rgb565(r, g, b):
    return ((int(r) & 0xF8) << 8) | ((int(g) & 0xFC) << 3) | (int(b) >> 3)


def main():
    pig_path, dog_path, output = sys.argv[1:4]
    lines = [
        "#pragma once",
        "#include <Arduino.h>",
        "",
        "// Generated by convert_pets.py from the user's reference images.",
        "// Native 16-bit RGB565 values, stored in flash.",
        "// Pixels equal to PET_SPRITE_TRANSPARENT are not drawn.",
        f"#define PET_SPRITE_TRANSPARENT 0x{TRANSPARENT:04X}",
        "",
    ]
    total = 0
    previews = []
    for name, path, cleaner in (
        ("pig", pig_path, clean_pig),
        ("frenchie", dog_path, clean_frenchie),
    ):
        im = extract(cleaner(Image.open(path)))
        scale = min(160 / im.width, 138 / im.height)
        size = (max(1, round(im.width * scale)), max(1, round(im.height * scale)))
        im = im.resize(size, Image.Resampling.LANCZOS)

        pixels = []
        arr = np.array(im)
        for y in range(im.height):
            for x in range(im.width):
                r, g, b, alpha = [int(v) for v in arr[y, x]]
                if alpha < 128:
                    pixels.append(TRANSPARENT)
                else:
                    c = rgb565(r, g, b)
                    if c == TRANSPARENT:
                        c ^= 0x0020
                    pixels.append(c)

        upper = name.upper()
        lines.append(f"static const int16_t {upper}_SPRITE_W = {im.width};")
        lines.append(f"static const int16_t {upper}_SPRITE_H = {im.height};")
        lines.append(f"static const uint16_t {upper}_SPRITE[] PROGMEM = {{")
        for k in range(0, len(pixels), 12):
            lines.append("  " + ", ".join(f"0x{v:04X}" for v in pixels[k:k+12]) + ",")
        lines.extend(["};", ""])
        total += len(pixels) * 2
        previews.append((name, im))
        print(f"{name}: {im.width}x{im.height}, RGB565 {len(pixels)*2} bytes")

    Path(output).write_text("\n".join(lines))
    print(f"total RGB565: {total} bytes")

    preview = Image.new("RGB", (380, 160), (174, 224, 235))
    x = 10
    for _, im in previews:
        a = np.array(im)
        a[:, :, 3] = np.where(a[:, :, 3] >= 128, 255, 0)
        tmp = Image.fromarray(a)
        preview.paste(tmp, (x, 150-im.height), tmp)
        x += 185
    preview.resize((760, 320), Image.Resampling.NEAREST).save(str(Path(output).with_suffix(".preview.png")))


if __name__ == "__main__":
    main()
