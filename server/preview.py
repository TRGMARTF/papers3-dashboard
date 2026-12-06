"""
Layout preview for the Paper S3 dashboard.

This renderer mirrors the FIRMWARE constants exactly (dashboard.ino), so a PNG
here is a faithful prediction of the panel. That is the point: the first real
photo showed the calendar looking cramped and the tab bar eating the bottom of
the photo. Fixing layout here costs seconds; flashing costs minutes.

Coordinate system: 960x540, origin top-left, tab bar at the bottom.
"""
from __future__ import annotations

import json
import re
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).parent
W, H = 960, 540

# --- must match dashboard.ino ---
TAB_H = 56
TAB_Y = H - TAB_H              # 484
PHOTO_H = TAB_Y                # photos are generated 960x484, never covered

INK = 0
PAPER = 255
GRAY_MID = 135
GRAY_LIGHT = 205
GRAY_PANEL = 246

MONTH_SHORT = ["", "янв", "фев", "мар", "апр", "мая", "июн",
               "июл", "авг", "сен", "окт", "ноя", "дек"]
DAY_SHORT = ["Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс"]

# All Y anchors below are TOPS of the text band (M5GFX setCursor semantics).
CLOCK_TOP = 44
CLOCK_RULE_Y = 84
DATE_TOP = 100
MONTH_TOP = 134
CAL_HEAD_TOP = 172
CAL_ROW0 = 30
CAL_CELL_W = 34
CAL_CELL_H = 27


def load_font_metrics(header: Path) -> dict:
    txt = header.read_text(encoding="utf-8")

    def grab(name: str) -> str:
        m = re.search(name + r"\[\]\s*PROGMEM\s*=\s*\{(.*?)\};", txt, re.S)
        if not m:
            raise SystemExit(f"no {name} in {header}")
        return m.group(1)

    bitmaps = [int(v, 0) for v in re.findall(r"0x[0-9A-Fa-f]+", grab("Bitmaps"))]
    grows = re.findall(
        r"\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*\}",
        grab("Glyphs"))
    glyphs = [tuple(int(x) for x in r) for r in grows]
    rrows = re.findall(r"\{\s*(0x[0-9A-Fa-f]+)\s*,\s*(0x[0-9A-Fa-f]+)\s*,\s*(\d+)\s*\}",
                       grab("Ranges"))
    ranges = [tuple(int(x, 0) for x in r) for r in rrows]
    m = re.search(r"0x([0-9A-Fa-f]+),\s*0x([0-9A-Fa-f]+),\s*(\d+),", txt)
    y_adv = int(m.group(3))
    # derive ascent/descent exactly like M5GFX getDefaultMetric()
    ab = bb = 0
    for (_off, _w, h, _adv, _xo, yo) in glyphs:
        a = -yo
        if a > ab:
            ab = a
        b = h - a
        if b > bb:
            bb = b
    return {"bitmaps": bitmaps, "glyphs": glyphs, "ranges": ranges,
            "y_adv": y_adv, "ascent": ab, "descent": bb, "height": ab + bb}


def glyph_index(cp: int, ranges):
    for lo, hi, base in ranges:
        if lo <= cp <= hi:
            return base + (cp - lo)
    return None


def draw_text(img, font, text, x, y_top, color=INK):
    """Emulate M5GFX exactly.

    In M5GFX, setCursor(x, y) positions y at the TOP of the metrics band, not at
    the baseline: draw_string computes cheight = metrics.height and drawChar adds
    metrics.y_offset (== -ascent). Effective baseline = y_top + height - descent.

    The earlier version treated y as a baseline, which is why every block in the
    preview sat ~19-26 px higher than on the real panel and the real screen looked
    "unchanged" no matter what constants I tuned.
    """
    px = img.load()
    bitmaps, glyphs, ranges = font["bitmaps"], font["glyphs"], font["ranges"]
    baseline = y_top + font["height"] - font["descent"]
    pen_x = x
    for ch in text:
        gi = glyph_index(ord(ch), ranges)
        if gi is None or gi >= len(glyphs):
            pen_x += font["y_adv"] // 3
            continue
        off, gw, gh, adv, xo, yo = glyphs[gi]
        if gw and gh:
            bx, by = pen_x + xo, baseline + yo
            base_bit = off * 8
            for r in range(gh):
                for c in range(gw):
                    b = bitmaps[(base_bit + r * gw + c) // 8]
                    if (b >> (7 - ((base_bit + r * gw + c) % 8))) & 1:
                        xx, yy = bx + c, by + r
                        if 0 <= xx < img.width and 0 <= yy < H:
                            px[xx, yy] = color
        pen_x += adv
    return pen_x


def text_width(font, text):
    w = 0
    for ch in text:
        gi = glyph_index(ord(ch), font["ranges"])
        w += font["y_adv"] // 3 if (gi is None or gi >= len(font["glyphs"])) else font["glyphs"][gi][3]
    return w


def draw_right(img, font, text, right_x, y, color=INK):
    draw_text(img, font, text, right_x - text_width(font, text), y, color)


def draw_center(img, font, text, cx, y, color=INK):
    draw_text(img, font, text, cx - text_width(font, text) // 2, y, color)


# ------------------------------------------------------------------ chrome
def tab_bar(img, active, labels, font):
    """Compact tab bar: thin strip, small inset buttons."""
    d = ImageDraw.Draw(img)
    d.rectangle([0, TAB_Y, W, H], fill=GRAY_LIGHT)
    d.line([(0, TAB_Y), (W, TAB_Y)], fill=INK, width=2)
    tw = W // len(labels)
    for i, label in enumerate(labels):
        x0 = i * tw
        if i == active:
            d.rectangle([x0 + 8, TAB_Y + 5, x0 + tw - 8, H - 9], outline=INK, width=2)
        draw_center(img, font, label, x0 + tw // 2, TAB_Y + 12)


def hline(img, x0, x1, y, color=GRAY_MID, width=1):
    ImageDraw.Draw(img).line([(x0, y), (x1, y)], fill=color, width=width)


def vline(img, x, y0, y1, color=GRAY_MID, width=1):
    ImageDraw.Draw(img).line([(x, y0), (x, y1)], fill=color, width=width)


def bar(img, x, y, w, h, pct, alarm_at=0.85):
    d = ImageDraw.Draw(img)
    pct = max(0.0, min(1.0, pct))
    d.rectangle([x, y, x + w, y + h], fill=GRAY_LIGHT, outline=INK, width=1)
    inner = int((w - 4) * pct)
    if inner > 0:
        d.rectangle([x + 2, y + 2, x + 2 + inner, y + h - 2], fill=INK)
    if pct >= alarm_at:
        d.rectangle([x - 4, y - 4, x + w + 4, y + h + 4], outline=INK, width=2)


def calendar_grid(img, cal, font, x, head_top, row0, max_bottom):
    d = ImageDraw.Draw(img)
    for i, n in enumerate(DAY_SHORT):
        draw_center(img, font, n, x + i * CAL_CELL_W + CAL_CELL_W // 2, head_top)
    first = int(cal.get("first_weekday", 0))
    days = int(cal.get("days_in_month", 31))
    today = int(cal.get("today_day", 0))
    row, col = 0, first
    for day in range(1, days + 1):
        top = head_top + row0 + row * CAL_CELL_H
        if top + CAL_CELL_H > max_bottom:
            break
        cx = x + col * CAL_CELL_W
        if day == today:
            d.rectangle([cx + 3, top + 2, cx + CAL_CELL_W - 3, top + CAL_CELL_H - 6],
                        fill=INK)
            draw_center(img, font, str(day), cx + CAL_CELL_W // 2, top, color=PAPER)
        else:
            draw_center(img, font, str(day), cx + CAL_CELL_W // 2, top)
        col += 1
        if col > 6:
            col, row = 0, row + 1


# ------------------------------------------------------------------ screens
def screen_weather(data, f28, f20, active=0):
    img = Image.new("L", (W, H), PAPER)
    w = data.get("weather") or {}
    cal = data.get("calendar") or {}
    date = data.get("date") or {}

    # left column
    draw_text(img, f28, data.get("time", "--:--"), 34, CLOCK_TOP)
    hline(img, 34, 300, CLOCK_RULE_Y, INK, 2)
    wd = DAY_SHORT[date.get("weekday", 0) % 7]
    draw_text(img, f20, f"{wd}, {date.get('day','?')} {MONTH_SHORT[date.get('month',1)]}",
              34, DATE_TOP)
    draw_text(img, f20, f"{cal.get('month_name','')} {cal.get('year','')}", 34, MONTH_TOP)
    calendar_grid(img, cal, f20, 34, CAL_HEAD_TOP, CAL_ROW0, TAB_Y - 6)

    # center column
    vline(img, 348, 26, TAB_Y - 24)
    draw_text(img, f28, f"{w.get('temp_current','--')}°", 380, 46)
    draw_text(img, f20, w.get("condition_label", ""), 380, 100)
    draw_text(img, f20, f"влажн. {w.get('humidity','--')}%", 380, 140)
    draw_text(img, f20, f"ветер {w.get('wind_speed','--')} м/с", 380, 176)
    draw_text(img, f20, f"сегодня {w.get('temp_min','')}° .. {w.get('temp_max','')}°",
              380, 226)

    # right column
    vline(img, 690, 26, TAB_Y - 24)
    draw_text(img, f20, "Прогноз", 716, 40)
    for i, fc in enumerate((w.get("forecast") or [])[:3]):
        yy = 96 + i * 68
        draw_text(img, f20, fc.get("day", ""), 716, yy)
        draw_text(img, f20, f"{fc.get('min','')}°", 774, yy)
        draw_text(img, f20, "..", 828, yy)
        draw_text(img, f20, f"{fc.get('max','')}°", 864, yy)
        if i < 2:
            hline(img, 716, 934, yy + 40, GRAY_LIGHT)

    tab_bar(img, active, ["Погода", "Диски", "Фото"], f20)
    return img


def screen_disk(disks, f28, f20, active=1, caption=""):
    img = Image.new("L", (W, H), PAPER)
    draw_text(img, f20, "Место на дисках", 30, 18)
    if caption:
        draw_right(img, f20, caption, W - 30, 18, color=90)
    hline(img, 0, 52, W, INK, 2) if False else hline(img, 0, W, 52, INK, 2)

    rows = disks[:5]
    top = 66
    limit = TAB_Y - 8
    row_h = min(74, (limit - top) // max(1, len(rows)))
    for i, dk in enumerate(rows):
        y = top + i * row_h
        draw_text(img, f20, dk.get("label", ""), 30, y + 6)
        bar(img, 250, y + 4, 330, 28, dk.get("use_pct", 0) / 100.0)
        draw_text(img, f20, f"{int(dk.get('use_pct', 0))}%", 596, y + 6)
        draw_text(img, f20, f"{dk.get('avail_h','')} своб. из {dk.get('size_h','')}",
                  690, y + 6)
        if i < len(rows) - 1:
            hline(img, 30, W - 30, y + row_h - 12, GRAY_LIGHT)

    tab_bar(img, active, ["Погода", "Диски", "Фото"], f20)
    return img


def screen_photo(frame_raw, f20, active=2, meta=None):
    """Photo occupies 960x484; the tab bar never covers it."""
    if frame_raw and len(frame_raw) == W * PHOTO_H:
        img = Image.new("L", (W, H), PAPER)
        img.paste(Image.frombytes("L", (W, PHOTO_H), frame_raw), (0, 0))
    else:
        img = Image.new("L", (W, H), PAPER)
        draw_center(img, f20, "кадр не получен", W // 2, 240)
    tab_bar(img, active, ["Погода", "Диски", "Фото"], f20)
    return img


# ------------------------------------------------------------------ data
def load_samples():
    d = HERE / "sample_api_display.json"
    k = HERE / "sample_api_disk.json"
    data = json.loads(d.read_text(encoding="utf-8")) if d.exists() else DEFAULT_DATA
    disks = json.loads(k.read_text(encoding="utf-8"))["disks"] if k.exists() else DEFAULT_DISKS
    return data, disks


DEFAULT_DATA = {
    "time": "11:29", "date": {"day": 6, "month": 12, "weekday": 6},
    "weather": {"temp_current": -13, "temp_min": -16, "temp_max": -10,
                "condition_label": "Переменная облачность", "humidity": 84,
                "wind_speed": 8,
                "forecast": [{"day": "Пн", "min": -10, "max": -8},
                             {"day": "Вт", "min": -8, "max": -4},
                             {"day": "Ср", "min": -8, "max": -6}]},
    "calendar": {"year": 2026, "month": 12, "month_name": "Декабрь",
                 "today_day": 6, "first_weekday": 1, "days_in_month": 31},
}

DEFAULT_DISKS = [
    {"label": "sdd1  sdc1", "use_pct": 60, "size_h": "916G", "avail_h": "319G"},
    {"label": "sdc1  sdd1", "use_pct": 6, "size_h": "916G", "avail_h": "817G"},
    {"label": "sdb1  sdb1", "use_pct": 82, "size_h": "687G", "avail_h": "89G"},
    {"label": "vg-root  /", "use_pct": 57, "size_h": "28G", "avail_h": "11G"},
    {"label": "sda1  /boot", "use_pct": 58, "size_h": "454M", "avail_h": "166M"},
]


def render_all(out: Path) -> list[Path]:
    fonts = HERE.parent / "tools"
    f20 = load_font_metrics(fonts / "ru_font20.h")
    f28 = load_font_metrics(fonts / "ru_font28.h")
    data, disks = load_samples()
    out.mkdir(parents=True, exist_ok=True)
    paths = []

    p = out / "screen_weather.png"
    screen_weather(data, f28, f20).save(p); paths.append(p)

    p = out / "screen_disk.png"
    screen_disk(disks, f28, f20).save(p); paths.append(p)

    frame = out / "frame_photo.raw"
    raw = frame.read_bytes() if frame.exists() and frame.stat().st_size == W * PHOTO_H else None
    p = out / "screen_photo.png"
    screen_photo(raw, f20).save(p); paths.append(p)
    return paths


def main() -> int:
    for p in render_all(HERE.parent / "tools" / "out"):
        print("wrote", p)
    return 0


if __name__ == "__main__":
    import sys
    sys.exit(main())
