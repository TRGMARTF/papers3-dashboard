"""
Render a photo for Paper S3's e-ink panel: 960x540, 16 gray levels.

Key finding from testing: naive resize + quantize gives a washed-out, flat image
because e-ink only has ~16 levels and the panel crushes highlights. The pipeline
must stretch contrast BEFORE quantizing, and dither to avoid banding.

Outputs: frame.raw (1 byte/pixel, 518400 B) and frame_preview.png.
"""
from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageOps

W, H = 960, 540
LEVELS = 16  # what the panel physically shows


def fit_cover(img: Image.Image) -> Image.Image:
    img = ImageOps.exif_transpose(img)
    src_ratio = img.width / img.height
    dst_ratio = W / H
    if src_ratio > dst_ratio:
        new_w = int(img.height * dst_ratio)
        left = (img.width - new_w) // 2
        img = img.crop((left, 0, left + new_w, img.height))
    else:
        new_h = int(img.width / dst_ratio)
        top = (img.height - new_h) // 2
        img = img.crop((0, top, img.width, top + new_h))
    return img.resize((W, H), Image.LANCZOS)


def to_epd(gray: Image.Image) -> Image.Image:
    """Contrast-stretch, then Floyd-Steinberg dither down to LEVELS."""
    # 1) Stretch to full range using robust percentiles (ignores outliers)
    hist = gray.histogram()
    total = sum(hist)
    lo = hi = 0
    acc = 0
    for i, c in enumerate(hist):
        acc += c
        if acc >= total * 0.02:
            lo = i
            break
    acc = 0
    for i in range(255, -1, -1):
        acc += hist[i]
        if acc >= total * 0.02:
            hi = i
            break
    if hi <= lo:
        lo, hi = 0, 255
    scale = 255.0 / (hi - lo)
    lut = [max(0, min(255, int((i - lo) * scale))) for i in range(256)]
    gray = gray.point(lut)

    # 2) Slight gamma lift so midtones read well on e-ink
    lut2 = [max(0, min(255, int(round(255 * ((i / 255.0) ** 0.95))))) for i in range(256)]
    gray = gray.point(lut2)

    # 3) Dither down to LEVELS using Floyd-Steinberg on the L image
    pal_img = gray.convert("L")
    return pal_img.quantize(colors=LEVELS, method=Image.Quantize.FASTOCTREE,
                            dither=Image.Dither.FLOYDSTEINBERG).convert("L")


def prepare(src: Path, out_dir: Path, label: str = "") -> tuple[int, int]:
    img = fit_cover(Image.open(src).convert("RGB"))
    gray = img.convert("L")
    epd = to_epd(gray)

    out_dir.mkdir(parents=True, exist_ok=True)
    raw = out_dir / "frame.raw"
    raw.write_bytes(epd.tobytes())
    preview = out_dir / "frame_preview.png"
    epd.save(preview)

    levels = sorted(set(epd.getdata()))
    print(f"source : {src.name} {Image.open(src).size}")
    print(f"raw    : {raw} ({raw.stat().st_size} bytes)")
    print(f"preview: {preview}")
    print(f"levels : {len(levels)} -> {levels[:5]}...{levels[-3:]}")
    print(f"mean   : {sum(levels)/len(levels):.0f}")
    return len(levels), len(preview.read_bytes())


def make_test_image(path: Path) -> None:
    from PIL import ImageFilter

    img = Image.new("RGB", (1600, 1000))
    d = ImageDraw.Draw(img)
    for y in range(1000):
        t = y / 1000
        d.line([(0, y), (1600, y)], fill=(int(20 + 120 * t), int(60 + 90 * t), int(140 - 60 * t)))
    for i in range(40):
        x = (i * 137) % 1500
        yy = (i * 211) % 900
        d.ellipse([x, yy, x + 120, yy + 120], fill=(230, 210, 120))
    img = img.filter(ImageFilter.GaussianBlur(2))
    img.save(path)


def main() -> int:
    out = Path(__file__).with_name("out")
    out.mkdir(exist_ok=True)
    src = Path(sys.argv[1]) if len(sys.argv) > 1 else out / "test_source.png"
    if not src.exists():
        make_test_image(src)
        print("created synthetic source")
    prepare(src, out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
