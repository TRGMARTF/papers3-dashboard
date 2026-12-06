"""
Generate an Adafruit-GFX-compatible bitmap font with Cyrillic for M5GFX.

Format facts (verified against Adafruit fontconvert.c AND M5GFX lgfx_fonts.cpp
GFXfont::drawChar, which decodes run-lengths of bits, 1 bit per pixel, MSB first):

  * Bitmaps are 1 bit per pixel, packed MSB-first, each glyph padded to a byte
    boundary. NOT one byte per pixel — that produced garbage on the panel.
  * Glyph bitmapOffset is a byte offset into the whole bitmap array.
  * yOffset is the pixel offset from the cursor (baseline) to the glyph top,
    negative above the baseline. Pillow's anchor="ls" gives exactly that.
  * Glyphs must be looked up through EncodeRange when the codepoint set is not
    contiguous, otherwise M5GFX indexes past the glyph table and the board
    crashes with an MMU fault.

Usage: python gen_font.py [px]   (default 20)
"""
from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

RANGES = [
    (0x0020, 0x007E),  # ASCII printable
    (0x00A0, 0x00BF),  # NBSP ° ± « » · etc.
    (0x0401, 0x045F),  # Cyrillic
    (0x2013, 0x2014),  # – —
    (0x2026, 0x2026),  # …
    (0x2116, 0x2116),  # №
    (0x20BD, 0x20BD),  # ₽
]

THRESHOLD = 110  # 1bpp cutoff; low enough to keep thin strokes


def find_ttf() -> str:
    for c in (r"C:\Windows\Fonts\DejaVuSans.ttf",
              r"C:\Windows\Fonts\arial.ttf",
              r"C:\Windows\Fonts\segoeui.ttf",
              r"C:\Windows\Fonts\tahoma.ttf"):
        if Path(c).exists():
            return c
    raise SystemExit("no TTF found")


def pack_glyph(img: Image.Image) -> list[int]:
    """Pack an L image into 1bpp MSB-first bytes, padded to a byte boundary."""
    out: list[int] = []
    acc = 0
    nbits = 0
    w, h = img.size
    px = img.load()
    for y in range(h):
        for x in range(w):
            acc = (acc << 1) | (1 if px[x, y] >= THRESHOLD else 0)
            nbits += 1
            if nbits == 8:
                out.append(acc)
                acc = 0
                nbits = 0
    if nbits:
        out.append(acc << (8 - nbits))
    return out


def build(px: int, ttf: str, base_name: str) -> tuple[str, dict]:
    font = ImageFont.truetype(ttf, px)
    ascent, descent = font.getmetrics()
    y_advance = ascent + descent

    codepoints: list[int] = []
    for lo, hi in RANGES:
        codepoints.extend(range(lo, hi + 1))

    bitmaps: list[int] = []
    glyphs: list[tuple[int, int, int, int, int, int]] = []
    skipped: list[int] = []

    for cp in codepoints:
        ch = chr(cp)
        try:
            x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
            advance = int(round(font.getlength(ch)))
        except Exception:
            skipped.append(cp)
            x0 = y0 = x1 = y1 = 0
            advance = px // 3

        w = x1 - x0
        h = y1 - y0
        if w <= 0 or h <= 0:
            glyphs.append((len(bitmaps), 0, 0, advance, 0, 0))
            continue
        if w > 255 or h > 255 or advance > 255:
            raise SystemExit(f"glyph 0x{cp:04X} too large for GFXfont ({w}x{h})")

        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")

        offset = len(bitmaps)
        bitmaps.extend(pack_glyph(img))
        # xOffset = x0, yOffset = y0 (both relative to the baseline cursor)
        glyphs.append((offset, w, h, advance, x0, y0))

    er: list[tuple[int, int, int]] = []
    idx = 0
    for lo, hi in RANGES:
        er.append((lo, hi, idx))
        idx += hi - lo + 1

    n = base_name
    L: list[str] = [
        "#pragma once",
        "#include <lgfx/v1/lgfx_fonts.hpp>",
        "",
        f"// {Path(ttf).name} {px}px, 1bpp GFXfont with Cyrillic",
        f"// glyphs={len(glyphs)} bitmapBytes={len(bitmaps)} ranges={len(er)}",
        "",
        f"const uint8_t {n}Bitmaps[] PROGMEM = {{",
    ]
    for i in range(0, len(bitmaps), 20):
        L.append("  " + ",".join(f"0x{b:02X}" for b in bitmaps[i:i + 20]) + ",")
    L += ["};", "", f"const lgfx::GFXglyph {n}Glyphs[] PROGMEM = {{"]
    for (off, w, h, adv, xo, yo) in glyphs:
        L.append(f"  {{ {off}, {w}, {h}, {adv}, {xo}, {yo} }},")
    L += ["};", "", f"const lgfx::EncodeRange {n}Ranges[] PROGMEM = {{"]
    for (lo, hi, base) in er:
        L.append(f"  {{ 0x{lo:04X}, 0x{hi:04X}, {base} }},")
    L += [
        "};",
        "",
        f"const lgfx::GFXfont {n} PROGMEM = {{",
        f"  (uint8_t*){n}Bitmaps,",
        f"  (lgfx::GFXglyph*){n}Glyphs,",
        f"  0x{RANGES[0][0]:04X}, 0x{RANGES[-1][1]:04X}, {y_advance},",
        f"  {len(er)}, (lgfx::EncodeRange*){n}Ranges }};",
        "",
    ]
    stats = {"glyphs": len(glyphs), "bitmap_bytes": len(bitmaps),
             "skipped": skipped, "px": px, "y_advance": y_advance}
    return "\n".join(L), stats


def main() -> int:
    px = int(sys.argv[1]) if len(sys.argv) > 1 else 20
    ttf = find_ttf()
    name = f"RuFont{px}"
    text, stats = build(px, ttf, name)
    out = Path(__file__).parent / f"ru_font{px}.h"
    out.write_text(text, encoding="utf-8")
    print(f"font   : {ttf}")
    print(f"size   : {px}px, yAdvance={stats['y_advance']}")
    print(f"glyphs : {stats['glyphs']}")
    print(f"bitmap : {stats['bitmap_bytes']} bytes (1bpp)")
    if stats["skipped"]:
        print(f"skipped: {[hex(c) for c in stats['skipped']]}")
    print(f"written: {out} ({out.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
