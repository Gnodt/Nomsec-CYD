#!/usr/bin/env python3
"""Convert Snort and Sudo reference images into TFT_eSPI RGB565 sprites.

Usage:
  python3 convert_pets.py pig.png frenchie.png skimmer_muncher/pet_sprites.h [preview.png]

Existing transparency is preserved. Images with an opaque white background
have that background removed by a flood fill from the edges.
Requires Pillow and NumPy.
"""
import sys
from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image

TRANSPARENT = 0xF81F
PADDING = 2
SPRITE_HEIGHT = 138


def largest_component(mask):
    h, w = mask.shape
    seen = np.zeros((h, w), dtype=bool)
    largest = []
    for y in range(h):
        for x in range(w):
            if not mask[y, x] or seen[y, x]:
                continue
            seen[y, x] = True
            comp = []
            q = deque([(x, y)])
            while q:
                cx, cy = q.popleft()
                comp.append((cx, cy))
                for nx in (cx - 1, cx, cx + 1):
                    for ny in (cy - 1, cy, cy + 1):
                        if (0 <= nx < w and 0 <= ny < h and mask[ny, nx]
                                and not seen[ny, nx]):
                            seen[ny, nx] = True
                            q.append((nx, ny))
            if len(comp) > len(largest):
                largest = comp
    out = np.zeros((h, w), dtype=bool)
    for x, y in largest:
        out[y, x] = True
    return out


def white_background(rgb):
    """Remove only near-white background connected to the image border."""
    h, w, _ = rgb.shape
    a = rgb.astype(int)
    mn, mx = a.min(axis=2), a.max(axis=2)
    light = (mn >= 218) & ((mx - mn) <= 32)
    bg = np.zeros((h, w), dtype=bool)
    q = deque()

    def seed(x, y):
        if 0 <= x < w and 0 <= y < h and light[y, x] and not bg[y, x]:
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
        seed(x - 1, y)
        seed(x + 1, y)
        seed(x, y - 1)
        seed(x, y + 1)
    return bg


def neighbors(a, fill=0):
    p = np.pad(a, 1, mode="constant", constant_values=fill)
    return [p[:-2, 1:-1], p[2:, 1:-1], p[1:-1, :-2], p[1:-1, 2:]]


def extract(im):
    im = im.convert("RGBA")
    a = np.array(im)
    if np.any(a[:, :, 3] < 250):
        alpha = a[:, :, 3].astype(np.uint8)
        # Keep faint antialiased edges for resampling, discarding isolated specks.
        core = largest_component(alpha >= 128)
    else:
        core = largest_component(~white_background(a[:, :, :3]))
        alpha = np.where(core, 255, 0).astype(np.uint8)

    supported = core.copy()
    for _ in range(2):
        expanded = supported.copy()
        for n in neighbors(supported, False):
            expanded |= n
        supported = expanded

    if np.any(a[:, :, 3] < 250):
        # Remove the slight transparency of the artwork's otherwise solid interior.
        alpha = np.minimum(255, np.rint(alpha.astype(float) * 255 / 250)).astype(np.uint8)
    else:
        # Soften pale pixels immediately outside a dark outline on a white background.
        inner4 = np.ones_like(core)
        for n in neighbors(core, False):
            inner4 &= n
        boundary = core & ~inner4
        rgb = a[:, :, :3].astype(int)
        pale = boundary & (rgb.min(axis=2) > 150) & ((rgb.max(axis=2) - rgb.min(axis=2)) < 65)
        # Drop pale fringe only when it is adjacent to dark outline pixels.
        dark = rgb.max(axis=2) < 140
        near_dark = np.zeros_like(core)
        for n in neighbors(dark, False):
            near_dark |= n
        alpha[pale & near_dark] = 0

    alpha[~supported] = 0

    # Extend solid interior colors into the edge and transparent area so that
    # resampling cannot mix white or undefined background colors into the outline.
    solid = (alpha >= 245) & core
    for n in neighbors(alpha >= 128, False):
        solid &= n
    if not np.any(solid):
        raise ValueError("No foreground artwork found")
    colors = a[:, :, :3].astype(np.float32)
    filled = solid.copy()
    for _ in range(8):
        total = np.zeros_like(colors)
        count = np.zeros(filled.shape, dtype=np.float32)
        pc = np.pad(colors, ((1, 1), (1, 1), (0, 0)))
        for shifted_c, shifted_f in zip(
            [pc[:-2, 1:-1], pc[2:, 1:-1], pc[1:-1, :-2], pc[1:-1, 2:]],
            neighbors(filled, False),
        ):
            total += shifted_c * shifted_f[:, :, None]
            count += shifted_f
        add = (~filled) & (count > 0)
        colors[add] = total[add] / count[add, None]
        filled |= add

    # Interior texture remains exactly as in the source.
    out = np.zeros_like(a)
    out[:, :, :3] = a[:, :, :3]
    out[~solid, :3] = np.rint(colors[~solid]).astype(np.uint8)

    ys, xs = np.where(alpha >= 16)
    if len(xs) == 0:
        raise ValueError("No foreground artwork found")
    x0, x1 = int(xs.min()), int(xs.max()) + 1
    y0, y1 = int(ys.min()), int(ys.max()) + 1
    h, w = alpha.shape
    if x0 == 0 or y0 == 0 or x1 == w or y1 == h:
        raise ValueError("Artwork touches the source image edge; check for clipping")

    out[:, :, 3] = alpha
    cut = Image.fromarray(out).crop((x0, y0, x1, y1))
    available = SPRITE_HEIGHT - 2 * PADDING
    scale = min((160 - 2 * PADDING) / cut.width, available / cut.height)
    size = (max(1, round(cut.width * scale)), max(1, round(cut.height * scale)))
    cut = cut.resize(size, Image.Resampling.LANCZOS)

    # Trim resampling fringe only, then add an exact transparent border.
    small = np.array(cut)
    small[:, :, 3] = np.where(small[:, :, 3] >= 112, 255, 0)
    cut = Image.fromarray(small)
    cut = cut.crop(cut.getchannel("A").getbbox())
    final = Image.new("RGBA", (cut.width + 2 * PADDING, cut.height + 2 * PADDING), (0, 0, 0, 0))
    final.paste(cut, (PADDING, PADDING))
    return final


def rgb565(r, g, b):
    return ((int(r) & 0xF8) << 8) | ((int(g) & 0xFC) << 3) | (int(b) >> 3)


def main():
    if len(sys.argv) not in (4, 5):
        raise SystemExit(__doc__)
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
    for name, path in (("pig", pig_path), ("frenchie", dog_path)):
        im = extract(Image.open(path))
        arr = np.array(im)
        grid = np.full((im.height, im.width), TRANSPARENT, dtype=np.uint16)
        for y in range(im.height):
            for x in range(im.width):
                r, g, b, alpha = [int(v) for v in arr[y, x]]
                if alpha:
                    c = rgb565(r, g, b)
                    if c == TRANSPARENT:
                        c ^= 0x0020
                    grid[y, x] = c

        opaque = grid != TRANSPARENT
        edge_count = int(opaque[0, :].sum() + opaque[-1, :].sum()
                         + opaque[1:-1, 0].sum() + opaque[1:-1, -1].sum())
        if edge_count:
            raise ValueError(f"{name}: {edge_count} foreground pixels touch the sprite edge")
        ys, xs = np.where(opaque)
        print(f"{name}: {im.width}x{im.height}, RGB565 {grid.size * 2} bytes; "
              f"clear margins left={xs.min()}, top={ys.min()}, "
              f"right={im.width-1-xs.max()}, bottom={im.height-1-ys.max()}; "
              f"edge pixels={edge_count}")

        upper = name.upper()
        pixels = [int(v) for v in grid.flat]
        lines.append(f"static const int16_t {upper}_SPRITE_W = {im.width};")
        lines.append(f"static const int16_t {upper}_SPRITE_H = {im.height};")
        lines.append(f"static const uint16_t {upper}_SPRITE[] PROGMEM = {{")
        for k in range(0, len(pixels), 12):
            lines.append("  " + ", ".join(f"0x{v:04X}" for v in pixels[k:k+12]) + ",")
        lines.extend(["};", ""])
        total += len(pixels) * 2
        previews.append(im)

    Path(output).write_text("\n".join(lines))
    print(f"total RGB565: {total} bytes")

    if len(sys.argv) == 5:
        preview = Image.new("RGB", (380, 160), (174, 224, 235))
        x = 10
        for im in previews:
            preview.paste(im, (x, 150 - im.height), im)
            x += 185
        preview.resize((760, 320), Image.Resampling.NEAREST).save(sys.argv[4])


if __name__ == "__main__":
    main()
