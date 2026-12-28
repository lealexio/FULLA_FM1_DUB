#!/usr/bin/env python3
"""
Convert the generated retro pixel-art concept images into compact indexed-palette
C sprites stored in Flash (.rodata) for FULLA FM1 DUB's 240x240 RGB565 compositor.

Palette index 0 is transparent (background masked cleanly by border flood-fill + luminance).
Outputs:
  - fulla-fm1-dub/core/ui/ui_sprites.h
  - fulla-fm1-dub/core/ui/ui_sprites.c
"""

import collections
import pathlib
import sys
from PIL import Image

NJD_SRC = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path("njd_ui.jpg")
SHEET_SRC = pathlib.Path(sys.argv[2]) if len(sys.argv) > 2 else pathlib.Path("ui_concept_sheet.jpg")
OUT_DIR = pathlib.Path(__file__).resolve().parents[1] / "core" / "ui"
PREVIEW_DIR = pathlib.Path("/tmp/fulla_sprite_preview")


def rgb565(r: int, g: int, b: int) -> int:
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3)


def remove_bg_floodfill(img: Image.Image, thresh: int = 38) -> Image.Image:
    """Flood-fill dark background connected to image borders so interior dark details stay opaque."""
    rgba = img.convert("RGBA")
    px = rgba.load()
    w, h = rgba.size

    # Estimate background color from 4 corners
    corners = [px[0, 0][:3], px[w - 1, 0][:3], px[0, h - 1][:3], px[w - 1, h - 1][:3]]
    bg_r = sum(c[0] for c in corners) // 4
    bg_g = sum(c[1] for c in corners) // 4
    bg_b = sum(c[2] for c in corners) // 4

    def is_bg(r: int, g: int, b: int) -> bool:
        return (abs(r - bg_r) + abs(g - bg_g) + abs(b - bg_b)) <= thresh

    visited = bytearray(w * h)
    q = collections.deque()
    for x in range(w):
        q.append((x, 0))
        q.append((x, h - 1))
    for y in range(h):
        q.append((0, y))
        q.append((w - 1, y))

    while q:
        x, y = q.popleft()
        idx = y * w + x
        if visited[idx]:
            continue
        visited[idx] = 1
        r, g, b, _ = px[x, y]
        if not is_bg(r, g, b):
            continue
        px[x, y] = (0, 0, 0, 0)
        if x > 0:
            q.append((x - 1, y))
        if x + 1 < w:
            q.append((x + 1, y))
        if y > 0:
            q.append((x, y - 1))
        if y + 1 < h:
            q.append((x, y + 1))

    return rgba


def build_sprite(name: str, src: Image.Image, crop_box: tuple, target_size: tuple,
                 bg_thresh: int = 44, max_colors: int = 31) -> tuple:
    cropped = src.crop(crop_box)
    resized = cropped.resize(target_size, Image.Resampling.LANCZOS)
    rgba = remove_bg_floodfill(resized, thresh=bg_thresh)

    # Quantize only opaque pixels to <= max_colors
    w, h = rgba.size
    rgb_for_q = Image.new("RGB", (w, h), (10, 14, 18))
    rgb_for_q.paste(rgba, mask=rgba.split()[3])
    q_img = rgb_for_q.quantize(colors=max_colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    raw_pal = q_img.getpalette() or []
    q_px = q_img.load()
    a_px = rgba.load()

    pal565 = [0]  # index 0 = transparent
    for i in range(max_colors):
        r, g, b = raw_pal[i * 3 : i * 3 + 3] if (i * 3 + 2) < len(raw_pal) else (0, 0, 0)
        pal565.append(rgb565(r, g, b))

    indices = bytearray(w * h)
    preview = Image.new("RGB", (w, h), (10, 14, 18))
    p_px = preview.load()
    for y in range(h):
        for x in range(w):
            if a_px[x, y][3] < 128:
                indices[y * w + x] = 0
            else:
                idx = min(q_px[x, y] + 1, max_colors)
                indices[y * w + x] = idx
                c565 = pal565[idx]
                p_px[x, y] = (((c565 >> 11) & 0x1F) << 3,
                              ((c565 >> 5) & 0x3F) << 2,
                              (c565 & 0x1F) << 3)

    PREVIEW_DIR.mkdir(parents=True, exist_ok=True)
    preview.save(PREVIEW_DIR / f"{name}.png")
    return (name, w, h, pal565, bytes(indices))


def main() -> None:
    njd_img = Image.open(NJD_SRC)
    sheet_img = Image.open(SHEET_SRC)

    # Crops tuned to isolate pure hardware art (zero baked-in UI text/borders)
    sprites = [
        build_sprite("sprite_njd",  njd_img,   (282, 198, 742, 620), (114, 96), bg_thresh=42, max_colors=47),
        build_sprite("sprite_syn",  sheet_img, (658, 134, 955, 290), (138, 76), bg_thresh=46, max_colors=47),
        build_sprite("sprite_lick", sheet_img, ( 48, 652, 262, 808), ( 92, 68), bg_thresh=44, max_colors=47),
        build_sprite("sprite_pre",  sheet_img, (574, 644, 980, 804), (166, 66), bg_thresh=42, max_colors=63),
    ]

    hdr = """#ifndef FULLA_UI_SPRITES_H
#define FULLA_UI_SPRITES_H

#include <stdint.h>

typedef struct {
    uint16_t width;
    uint16_t height;
    uint8_t  pal_len;
    const uint16_t *palette; /* RGB565, index 0 = transparent */
    const uint8_t  *pixels;  /* row-major palette indices */
} fulla_sprite_t;

extern const fulla_sprite_t FULLA_SPRITE_NJD;
extern const fulla_sprite_t FULLA_SPRITE_SYN;
extern const fulla_sprite_t FULLA_SPRITE_LICK;
extern const fulla_sprite_t FULLA_SPRITE_PRE;

#endif /* FULLA_UI_SPRITES_H */
"""

    lines = ['#include "ui/ui_sprites.h"', ""]
    total_bytes = 0
    for name, w, h, pal, pixels in sprites:
        upper = name.upper()
        lines.append(f"static const uint16_t {name}_pal[{len(pal)}] = {{")
        pal_chunks = [f"0x{c:04X}u" for c in pal]
        for i in range(0, len(pal_chunks), 8):
            lines.append("    " + ", ".join(pal_chunks[i : i + 8]) + ",")
        lines.append("};")
        lines.append(f"static const uint8_t {name}_px[{len(pixels)}] = {{")
        for i in range(0, len(pixels), 16):
            row = ", ".join(str(b) for b in pixels[i : i + 16])
            lines.append("    " + row + ",")
        lines.append("};")
        lines.append(f"const fulla_sprite_t FULLA_{upper} = {{")
        lines.append(f"    {w}u, {h}u, {len(pal)}u, {name}_pal, {name}_px")
        lines.append("};")
        lines.append("")
        total_bytes += len(pal) * 2 + len(pixels)
        print(f"Generated FULLA_{upper}: {w}x{h} ({len(pixels) + len(pal)*2} bytes)")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    (OUT_DIR / "ui_sprites.h").write_text(hdr, encoding="utf-8")
    (OUT_DIR / "ui_sprites.c").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Total Flash size for all 4 sprites: {total_bytes} bytes ({total_bytes / 1024:.1f} KiB)")


if __name__ == "__main__":
    main()
