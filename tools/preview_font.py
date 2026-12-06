"""
Render the generated 1bpp font to a PNG preview using the SAME decode rules M5GFX
uses, so the preview is evidence about the font data, not about Pillow.

M5GFX GFXfont::drawChar semantics used here:
  - bitmaps: 1bpp, MSB first, per-glyph padded to byte boundary
  - pen x starts at glyph xOffset, y at glyph yOffset, both from baseline
  - advance by xAdvance after drawing
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).parent


def load_font(header: Path) -> tuple[list[int], list[tuple[int, ...]], list[tuple[int, int, int]], int, int, int, int]:
    txt = header.read_text(encoding="utf-8")

    def grab(name: str) -> str:
        m = re.search(name + r"\[\]\s*PROGMEM\s*=\s*\{(.*?)\};", txt, re.S)
        if not m:
            raise SystemExit(f"cannot find {name}")
        return m.group(1)

    bitmaps = [int(v, 0) for v in re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", grab("Bitmaps"))]
    glyph_rows = re.findall(r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*\}",
                            grab("Glyphs"))
    glyphs = [tuple(int(x) for x in row) for row in glyph_rows]
    range_rows = re.findall(r"\{\s*(0x[0-9A-Fa-f]+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,\s*(\d+)\s*\}",
                            grab("Ranges"))
    ranges = [tuple(int(x, 0) for x in row) for row in range_rows]
    m = re.search(r"0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+),\s*(\d+),\s*(\d+),", txt)
    y_adv = int(m.group(3))
    return bitmaps, glyphs, ranges, y_adv


def glyph_index(cp: int, ranges: list[tuple[int, int, int]]) -> int | None:
    for lo, hi, base in ranges:
        if lo <= cp <= hi:
            return base + (cp - lo)
    return None


def render(text: str, header: Path, out: Path, w: int = 900, h: int = 260) -> None:
    bitmaps, glyphs, ranges, y_adv = load_font(header)
    img = Image.new("L", (w, h), 255)  # white background
    px = img.load()

    pen_x, pen_y = 10, 60
    for ch in text:
        if ch == "\n":
            pen_x = 10
            pen_y += y_adv
            continue
        gi = glyph_index(ord(ch), ranges)
        if gi is None or gi >= len(glyphs):
            pen_x += 8
            continue
        off, gw, gh, adv, xo, yo = glyphs[gi]
        if gw and gh:
            bx = pen_x + xo
            by = pen_y + yo
            bitpos = off * 8
            for r in range(gh):
                for c in range(gw):
                    byte = bitmaps[(bitpos + r * gw + c) // 8]
                    bit = (byte >> (7 - ((bitpos + r * gw + c) % 8))) & 1
                    if bit:
                        xx, yy = bx + c, by + r
                        if 0 <= xx < w and 0 <= yy < h:
                            px[xx, yy] = 0
        pen_x += adv
    img.save(out)
    print(f"rendered {len(text)} chars -> {out}")


def main() -> int:
    out_dir = HERE / "out"
    out_dir.mkdir(exist_ok=True)
    for size in (20, 28):
        header = HERE / f"ru_font{size}.h"
        if not header.exists():
            continue
        sample = "Привет, мир! Пн Вт Ср Чт Пт Сб Вс"
        render(sample, header, out_dir / f"font{size}_preview.png")
        sample2 = "Занято 551 ГБ · Свободно 319 ГБ"
        render(sample2, header, out_dir / f"font{size}_disk.png")
    return 0


if __name__ == "__main__":
    sys.exit(main())
