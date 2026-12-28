#!/usr/bin/env python3
"""
Convert the monochrome FULLA AUDIO boot logo to a tiny 1-bit packed C bitmap.
Stored in Flash (.rodata), zero RAM cost, ~2 KiB total.
"""

import pathlib
import sys
from PIL import Image

SRC = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path("logo.jpg")
OUT_DIR = pathlib.Path(__file__).resolve().parents[1] / "core" / "ui"
MAX_W = 180


def main() -> None:
    gray = Image.open(SRC).convert("L")
    # Crop tightly to non-black logo pixels
    bbox = gray.point(lambda p: 255 if p > 80 else 0).getbbox()
    assert bbox is not None, "Logo image appears empty"
    cropped = gray.crop(bbox)

    w, h = cropped.size
    if w > MAX_W:
        nh = max(1, round(h * (MAX_W / w)))
        cropped = cropped.resize((MAX_W, nh), Image.Resampling.LANCZOS)
        w, h = cropped.size

    px = cropped.load()
    row_bytes = (w + 7) // 8
    data = bytearray(row_bytes * h)
    for y in range(h):
        for x in range(w):
            if px[x, y] >= 128:
                data[y * row_bytes + (x >> 3)] |= 1 << (7 - (x & 7))

    hdr = f"""#ifndef FULLA_UI_BOOT_LOGO_H
#define FULLA_UI_BOOT_LOGO_H

#include <stdint.h>

#define FULLA_LOGO_W         {w}u
#define FULLA_LOGO_H         {h}u
#define FULLA_LOGO_ROW_BYTES {row_bytes}u

extern const uint8_t FULLA_BOOT_LOGO_1BPP[{len(data)}u];

#endif /* FULLA_UI_BOOT_LOGO_H */
"""

    lines = ['#include "ui/ui_boot_logo.h"', ""]
    lines.append(f"const uint8_t FULLA_BOOT_LOGO_1BPP[{len(data)}u] = {{")
    for i in range(0, len(data), 16):
        chunk = ", ".join(f"0x{b:02X}u" for b in data[i : i + 16])
        lines.append("    " + chunk + ",")
    lines.append("};")
    lines.append("")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    (OUT_DIR / "ui_boot_logo.h").write_text(hdr, encoding="utf-8")
    (OUT_DIR / "ui_boot_logo.c").write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated 1-bit boot logo: {w}x{h} ({len(data)} bytes = {len(data)/1024:.2f} KiB)")


if __name__ == "__main__":
    main()
