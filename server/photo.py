"""Immich -> e-ink frame pipeline.

The board cannot decode JPEG (drawJpg returns FAIL, verified on hardware), so the
server converts photos to a raw 960x540 8-bit grayscale frame that the board only
has to transport and paint.

Design notes from testing on the real panel:
  * A naive convert+resize looks washed out and flat; the panel crushes highlights.
    So: robust contrast stretch (2%..98% percentiles) then Floyd-Steinberg dither
    down to 16 levels (what ED047TC1 physically shows).
  * Random selection must avoid repeating the previous photo.
  * Everything is cached, so repeated requests in the same hour are instant.
"""
from __future__ import annotations

import json
import logging
import random
import shutil
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

from PIL import Image, ImageDraw, ImageOps

logger = logging.getLogger(__name__)

W, H = 960, 484          # photo area only: the tab bar (56 px) is drawn by firmware
LEVELS = 16

CACHE_DIR = Path(__file__).resolve().parent / "cache"
STATE_FILE = CACHE_DIR / "state.json"
# Keeps a few recent frames for debugging/eyeballing without ever growing.
KEEP_FRAMES = 3


def _prune_cache() -> None:
    """Keep only the live frame plus the newest KEEP_FRAMES timestamped pairs.

    Bug found in testing: pruning .raw and .png as two independent lists left
    orphans when several rebuilds happened inside the same second (mtime ties),
    and the directory grew to 9 files. Now pairs are grouped by their timestamp
    stem and the *union* is trimmed, so the count is deterministic.
    """
    try:
        stems: dict[str, list[Path]] = {}
        for p in CACHE_DIR.iterdir():
            if not p.is_file():
                continue
            if p.name.startswith("frame_") and p.suffix in (".raw", ".png"):
                stems.setdefault(p.stem, []).append(p)

        # Newest first by the timestamp encoded in the name (not mtime: ties).
        ordered = sorted(stems.keys(), reverse=True)
        for stem in ordered[KEEP_FRAMES:]:
            for p in stems[stem]:
                p.unlink(missing_ok=True)

        # Stray files from earlier experiments.
        for p in CACHE_DIR.glob("*.jpg"):
            p.unlink(missing_ok=True)
    except Exception as e:                      # never fail a request over cleanup
        logger.warning("cache prune failed: %s", e)


def cache_stats() -> dict:
    total = 0
    files = 0
    for p in CACHE_DIR.glob("*"):
        if p.is_file():
            total += p.stat().st_size
            files += 1
    return {"files": files, "bytes": total,
            "mb": round(total / (1024 * 1024), 2),
            "keep_frames": KEEP_FRAMES}


class ImmichError(RuntimeError):
    pass


def _immich_get(base: str, key: str, path: str, timeout: int = 30) -> bytes:
    url = base.rstrip("/") + path
    req = urllib.request.Request(url)
    req.add_header("x-api-key", key)
    req.add_header("Accept", "*/*")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read()
    except urllib.error.HTTPError as e:
        raise ImmichError(f"HTTP {e.code} for {path}") from e
    except Exception as e:
        raise ImmichError(f"{type(e).__name__}: {e}") from e


def _immich_post_json(base: str, key: str, path: str, body: dict, timeout: int = 30) -> bytes:
    url = base.rstrip("/") + path
    data = json.dumps(body).encode()
    req = urllib.request.Request(url, data=data, method="POST")
    req.add_header("x-api-key", key)
    req.add_header("Content-Type", "application/json")
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read()
    except urllib.error.HTTPError as e:
        raise ImmichError(f"HTTP {e.code} for {path}") from e
    except Exception as e:
        raise ImmichError(f"{type(e).__name__}: {e}") from e


def pick_asset(base: str, key: str, album_ids: list[str]) -> dict:
    """Random IMAGE from the album, avoiding the immediately previous one."""
    last_id = None
    if STATE_FILE.exists():
        try:
            last_id = json.loads(STATE_FILE.read_text()).get("last_asset_id")
        except Exception:
            pass

    for _ in range(4):
        raw = _immich_post_json(base, key, "/api/search/random",
                                {"albumIds": album_ids, "size": 4})
        items = json.loads(raw)
        images = [a for a in items if a.get("type") == "IMAGE"] or items
        if not images:
            raise ImmichError("album returned no images")
        pick = random.choice(images)
        if pick.get("id") != last_id or len(images) == 1:
            CACHE_DIR.mkdir(parents=True, exist_ok=True)
            STATE_FILE.write_text(json.dumps({"last_asset_id": pick.get("id"),
                                              "picked_at": int(time.time())}))
            return pick
    pick = images[0]
    STATE_FILE.write_text(json.dumps({"last_asset_id": pick.get("id"),
                                      "picked_at": int(time.time())}))
    return pick


def fit_cover(img: Image.Image) -> Image.Image:
    img = ImageOps.exif_transpose(img)
    r_src, r_dst = img.width / img.height, W / H
    if r_src > r_dst:
        nw = int(img.height * r_dst)
        left = (img.width - nw) // 2
        img = img.crop((left, 0, left + nw, img.height))
    else:
        nh = int(img.width / r_dst)
        top = (img.height - nh) // 2
        img = img.crop((0, top, img.width, top + nh))
    return img.resize((W, H), Image.LANCZOS)


def fit_contain(img: Image.Image, paper: int = 235) -> Image.Image:
    """Whole photo visible, letterboxed on a light paper tone (no cropping)."""
    img = ImageOps.exif_transpose(img)
    img.thumbnail((W, H), Image.LANCZOS)
    canvas = Image.new("L", (W, H), paper)
    canvas.paste(img.convert("L"), ((W - img.width) // 2, (H - img.height) // 2))
    return canvas


def to_epd(gray: Image.Image) -> Image.Image:
    """Contrast stretch on robust percentiles, then dither to LEVELS."""
    hist = gray.histogram()
    total = sum(hist) or 1
    lo, hi, acc = 0, 255, 0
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
    if hi - lo < 16:
        lo, hi = 0, 255
    scale = 255.0 / (hi - lo)
    gray = gray.point([max(0, min(255, int((i - lo) * scale))) for i in range(256)])
    return gray.quantize(colors=LEVELS, method=Image.Quantize.FASTOCTREE,
                         dither=Image.Dither.FLOYDSTEINBERG).convert("L")


def _caption(img: Image.Image, asset: dict) -> None:
    """Small date stamp bottom-right, e-ink friendly (dark on light paper)."""
    exif = asset.get("exifInfo") or {}
    when = (exif.get("dateTimeOriginal") or asset.get("fileCreatedAt") or "")[:10]
    if not when:
        return
    d = ImageDraw.Draw(img)
    text = when
    pad = 6
    tw = 6 * len(text) + 2 * pad
    th = 16
    x0, y0 = W - tw - 12, H - th - 12
    d.rectangle([x0, y0, W - 12, H - 12], fill=245)
    d.text((x0 + pad, y0 + 4), text, fill=20)


def build_frame(asset_bytes: bytes, asset: dict, crop: bool = True) -> bytes:
    import io
    img = Image.open(io.BytesIO(asset_bytes))
    gray = fit_cover(img).convert("L") if crop else fit_contain(img)
    epd = to_epd(gray)
    if crop:
        _caption(epd, asset)
    return epd.tobytes()


def render_photo(base: str, key: str, album_ids: list[str], crop: bool = True,
                 force: bool = False, ttl_seconds: int = 1800) -> tuple[bytes, dict]:
    """Return (raw_bytes, meta). Cached for ttl_seconds unless force.

    Default TTL is 30 min, matching the dashboard's "rotate photo every 30 min"
    setting. Each rebuild prunes old files so the cache cannot accumulate.
    """
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    frame_path = CACHE_DIR / "frame.raw"
    meta_path = CACHE_DIR / "frame.json"

    if not force and frame_path.exists() and meta_path.exists():
        try:
            meta = json.loads(meta_path.read_text())
            if (time.time() - meta.get("generated_at", 0) < ttl_seconds
                    and meta.get("crop") == crop
                    and len(frame_path.read_bytes()) == W * H):
                return frame_path.read_bytes(), meta
        except Exception:
            pass

    asset = pick_asset(base, key, album_ids)
    aid = asset["id"]
    # "preview" is a 1440x2560 JPEG (~300-480 KB): best quality/size balance.
    blob = _immich_get(base, key, f"/api/assets/{aid}/thumbnail?size=preview", timeout=45)
    raw = build_frame(blob, asset, crop=crop)
    if len(raw) != W * H:
        raise ImmichError(f"unexpected frame size {len(raw)}")

    # Keep a timestamped copy for eyeballing, then prune to KEEP_FRAMES.
    stamp = time.strftime("%Y%m%d-%H%M%S")
    (CACHE_DIR / f"frame_{stamp}.raw").write_bytes(raw)
    try:
        Image.frombytes("L", (W, H), raw).save(CACHE_DIR / f"frame_{stamp}.png")
    except Exception:
        pass
    _prune_cache()

    frame_path.write_bytes(raw)
    meta = {
        "asset_id": aid,
        "file": asset.get("originalFileName"),
        "generated_at": int(time.time()),
        "crop": crop,
        "levels": LEVELS,
        "width": W, "height": H,
        "bytes": len(raw),
        "cache": cache_stats(),
    }
    meta_path.write_text(json.dumps(meta, ensure_ascii=False))
    logger.info("photo frame built: asset=%s bytes=%d cache=%s",
                aid, len(raw), meta["cache"])
    return raw, meta
