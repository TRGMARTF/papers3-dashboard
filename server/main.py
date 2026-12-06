"""
Smart Display API for the M5Stack Paper S3 dashboard.

Changes vs the original service:
  * Telegram bot removed. It was calling get_me() at startup, timing out, and
    taking the whole API down with it (lifespan raised -> uvicorn exited).
  * /api/display no longer returns tasks (not shown on the device).
  * /api/disk added: only real block filesystems, no tmpfs/overlay noise.
  * /api/photo/frame added: 960x540 8-bit grayscale raw frame, prepared here
    because the board cannot decode JPEG (drawJpg returns false on hardware).

Everything else (weather via Open-Meteo, calendar, SQLite events) is untouched.
"""
import logging
import os
from contextlib import asynccontextmanager
from datetime import datetime, date, timedelta

from dotenv import load_dotenv
load_dotenv()

from fastapi import FastAPI, Depends, HTTPException, Query
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import Response
from sqlalchemy.orm import Session

import disks as diskmod
import photo as photomod
from db import get_db, init_db, Event
from weather import get_weather

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(name)s: %(message)s",
)
logger = logging.getLogger(__name__)

WEATHER_LAT = float(os.getenv("WEATHER_LAT", "55.75"))
WEATHER_LON = float(os.getenv("WEATHER_LON", "37.62"))
API_SECRET = os.getenv("API_SECRET", "")

IMMICH_URL = os.getenv("IMMICH_URL", "http://127.0.0.1:2283")
IMMICH_API_KEY = os.getenv("IMMICH_API_KEY", "")
IMMICH_ALBUM_ID = os.getenv("IMMICH_ALBUM_ID", "")
DISK_ALARM_PCT = int(os.getenv("DISK_ALARM_PCT", "85"))

MONTH_NAMES = [
    "", "Январь", "Февраль", "Март", "Апрель", "Май", "Июнь",
    "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь",
]


@asynccontextmanager
async def lifespan(app: FastAPI):
    init_db()
    logger.info("Database initialised; bot disabled by design")
    yield


app = FastAPI(title="PaperS3 Dashboard API", lifespan=lifespan)

app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["GET"],
    allow_headers=["*"],
)


def _check_secret(secret: str) -> None:
    if API_SECRET and secret != API_SECRET:
        raise HTTPException(status_code=403, detail="Forbidden")


def _build_calendar(today: date) -> dict:
    first_day = today.replace(day=1)
    if today.month == 12:
        last_day = today.replace(year=today.year + 1, month=1, day=1) - timedelta(days=1)
    else:
        last_day = today.replace(month=today.month + 1, day=1) - timedelta(days=1)

    return {
        "year": today.year,
        "month": today.month,
        "month_name": MONTH_NAMES[today.month],
        "today_day": today.day,
        "first_weekday": first_day.weekday(),
        "days_in_month": last_day.day,
    }


def _get_events(db: Session, today: date) -> dict:
    today_str = today.strftime("%Y-%m-%d")
    week_end = (today + timedelta(days=7)).strftime("%Y-%m-%d")

    rows = (
        db.query(Event)
        .filter(Event.event_date >= today_str, Event.event_date <= week_end)
        .order_by(Event.event_date, Event.event_time)
        .all()
    )

    today_events, week_events = [], []
    for e in rows:
        ev = {"id": e.id, "title": e.title, "date": e.event_date, "time": e.event_time}
        (today_events if e.event_date == today_str else week_events).append(ev)
    return {"events_today": today_events, "events_week": week_events}


@app.get("/api/display")
async def get_display_data(
    secret: str = "",
    db: Session = Depends(get_db),
):
    """Everything tab 1 needs. Tasks intentionally omitted."""
    _check_secret(secret)

    now = datetime.now()
    today = now.date()
    weather = await get_weather(db, WEATHER_LAT, WEATHER_LON)

    return {
        "timestamp": int(now.timestamp()),
        "time": now.strftime("%H:%M"),
        "date": {
            "iso": today.isoformat(),
            "day": today.day,
            "month": today.month,
            "year": today.year,
            "weekday": today.weekday(),
        },
        "weather": weather,
        "calendar": _build_calendar(today),
        "events": _get_events(db, today),
    }


@app.get("/api/disk")
def get_disk_data(secret: str = ""):
    """Tab 2: real filesystems only, pre-formatted for a 540px screen."""
    _check_secret(secret)
    try:
        items = diskmod.collect()
    except Exception as e:
        logger.error("disk collect failed: %s", e)
        raise HTTPException(status_code=500, detail="disk stats unavailable")
    payload = diskmod.as_payload(items, threshold=DISK_ALARM_PCT)
    payload["timestamp"] = int(datetime.now().timestamp())
    return payload


@app.get("/api/photo/frame")
def get_photo_frame(
    secret: str = "",
    crop: bool = Query(True, description="cover-crop (true) or letterbox (false)"),
    refresh: bool = Query(False, description="ignore cache and pick a new photo"),
):
    """Tab 3: raw 960x540 grayscale, 1 byte per pixel (518400 bytes)."""
    _check_secret(secret)
    if not IMMICH_API_KEY or not IMMICH_ALBUM_ID:
        raise HTTPException(status_code=503, detail="Immich API key or album id not configured")
    try:
        raw, meta = photomod.render_photo(
            IMMICH_URL, IMMICH_API_KEY, [IMMICH_ALBUM_ID],
            crop=crop, force=refresh, ttl_seconds=int(os.getenv("PHOTO_TTL", "3600")),
        )
    except photomod.ImmichError as e:
        logger.error("photo pipeline failed: %s", e)
        raise HTTPException(status_code=502, detail=f"immich: {e}")
    except Exception as e:
        logger.exception("photo pipeline crashed")
        raise HTTPException(status_code=500, detail=str(e))

    return Response(
        content=raw,
        media_type="application/octet-stream",
        headers={
            "X-Frame-Width": "960",
            "X-Frame-Height": "540",
            "X-Frame-Levels": str(photomod.LEVELS),
            "X-Asset-Id": meta.get("asset_id", ""),
            "X-Asset-File": meta.get("file", "") or "",
            "Cache-Control": "no-store",
        },
    )


@app.get("/api/photo/meta")
def get_photo_meta(secret: str = ""):
    _check_secret(secret)
    import json as _json
    meta_file = photomod.CACHE_DIR / "frame.json"
    if not meta_file.exists():
        raise HTTPException(status_code=404, detail="no frame cached yet")
    return _json.loads(meta_file.read_text())


@app.get("/api/stats")
def get_stats(secret: str = ""):
    """Operational visibility: is the cache growing? when was the last refresh?"""
    _check_secret(secret)
    import json as _json
    meta_file = photomod.CACHE_DIR / "frame.json"
    meta = _json.loads(meta_file.read_text()) if meta_file.exists() else None
    age = None
    if meta:
        age = int(datetime.now().timestamp()) - meta.get("generated_at", 0)
    return {
        "photo_cache": photomod.cache_stats(),
        "photo_age_seconds": age,
        "photo_ttl": int(os.getenv("PHOTO_TTL", "1800")),
        "last_photo": meta,
        "disk_alarm_pct": DISK_ALARM_PCT,
        "immich_configured": bool(IMMICH_API_KEY and IMMICH_ALBUM_ID),
    }


@app.get("/health")
def health():
    return {
        "status": "ok",
        "time": datetime.now().isoformat(),
        "immich_configured": bool(IMMICH_API_KEY and IMMICH_ALBUM_ID),
    }
