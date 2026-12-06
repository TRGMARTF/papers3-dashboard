# Paper S3 Dashboard

A three-tab e-ink dashboard for the **M5Stack Paper S3** (ESP32-S3, 960×540,
16 grayscale levels), fed by a small FastAPI service on a home server.

```
Immich ──┐
disks ───┼──→ FastAPI ──HTTP──→ Paper S3 ──→ e-ink
weather ─┘     (renders pixels)
```

The board never decodes images. `drawJpg()` returns `false` on this hardware
(measured), so the server converts photos to a raw 960×484 8-bit grayscale frame
and the board only transports and paints it.

## Tabs

| Tab | Content |
|---|---|
| **Погода** (Weather) | clock, date, month calendar, current conditions, 3-day forecast |
| **Диски** (Disks) | real filesystems only, fill bars, alarm border above 80% |
| **Фото** (Photo) | random photo from an Immich album, rotating every 30 min |

Battery percentage sits in the top-right corner. Errors render a sad-kitten card
("no Wi-Fi", "server unavailable", "no photo").

## Hardware facts (measured, not assumed)

These shaped the whole design:

| Finding | Consequence |
|---|---|
| Full refresh **1300–1400 ms**, fast mode **458 ms**, partial 240×200 **270 ms** | updates are budgeted, not continuous |
| Wi-Fi **857–1008 KB/s**, RSSI −46 dBm | a 465 KB frame costs ~0.5 s |
| `drawJpg()` → **false** | server-side rendering is mandatory |
| Touch INT is **GPIO48**, not an RTC pin; `ext0` → `ESP_ERR_INVALID_ARG` | **tap cannot wake from deep sleep** |
| Deep sleep + timer wake work; RTC memory survives | hybrid sleep is viable |
| RTC (BM8563) works once set | quiet hours are possible |
| USB-CDC resets the chip on port open (`reset reason 11`) | serial output is unreliable; diagnostics go to flash |
| FFat `begin(true)` formats on failure | it silently wiped the journal on every boot |

## Sleep model

Because tape cannot wake the chip, the board uses **hybrid sleep**:

1. wake on a 30-minute timer;
2. connect, fetch data, draw;
3. stay interactive for up to 60 s (45 s after the last tap) so tabs can be switched;
4. deep sleep again.

Quiet hours **00:00–05:29** show only a photo, with no other network work.

## Repository layout

```
firmware/
  dashboard/          main firmware (dashboard.ino + fonts + kitten)
  journal_view/       on-screen viewer for journal.log / battery.csv
  diagnostics/        one sketch per hardware question that was answered
server/
  main.py             FastAPI app (display / disk / photo / stats endpoints)
  photo.py            Immich → 16-level grayscale frame, with cache pruning
  disks.py            filesystem filtering (drops tmpfs/overlay noise)
  weather.py          Open-Meteo client with SQLite cache
  preview.py          renders screens to PNG using the firmware's own bitmaps
  systemd/            service, 30-min photo timer, logrotate
tools/
  gen_font.py         builds 1bpp Cyrillic GFXfonts from a TTF
  gen_kitten.py       draws the sad kitten as 1bpp art
  preview_font.py     proves font data renders correctly
  prep_photo.py       photo → e-ink framing/contrast experiments
docs/
  ARCHITECTURE.md     deep dive incl. every trap that cost time
  PLAN.md             original plan and rationale
  SETUP-HISTORY.md    environment setup notes (Arduino toolchain)
```

## Setup

### Firmware

1. Install the M5Stack Arduino core **3.3.10** and `M5Unified` 0.3.1, `M5GFX` 0.3.1,
   `ArduinoJson` 7.x.
2. Copy `firmware/dashboard/secrets.example.h` to `secrets.h` and fill in your
   Wi-Fi credentials and `API_BASE`.
3. Generate fonts (optional — prebuilt headers are included):
   `python tools/gen_font.py 20 && python tools/gen_font.py 28`
4. Build and flash:

```bash
arduino-cli compile --fqbn m5stack:esp32:m5stack_papers3 firmware/dashboard
arduino-cli upload  -p COM3 --fqbn m5stack:esp32:m5stack_papers3 firmware/dashboard
esptool --port COM3 --before usb-reset --after watchdog-reset flash_id
```

The last command is required: on native USB the RTS reset leaves the board in
the bootloader and the app never starts.

### Server

```bash
python3 -m venv /srv/papers3-api/.venv
/srv/papers3-api/.venv/bin/pip install fastapi uvicorn sqlalchemy httpx \
    python-dotenv pillow
cp .env.example .env      # then edit
install -m 644 systemd/*.service systemd/*.timer /etc/systemd/system/
install -m 644 systemd/logrotate.papers3-api /etc/logrotate.d/papers3-api
systemctl daemon-reload && systemctl enable --now papers3-api papers3-photo-refresh.timer
```

### Endpoints

| Path | Returns |
|---|---|
| `/api/display` | time, date, weather, calendar |
| `/api/disk` | real filesystems, pre-formatted for a 540 px screen |
| `/api/photo/frame` | raw 960×484 8-bit grayscale (464640 bytes) |
| `/api/photo/meta` | metadata of the last frame |
| `/api/stats` | cache size, frame age, config |
| `/health` | liveness |

## Diagnostics without serial

USB-CDC resets the chip when the host opens the port, so serial output is not
reliable. The firmware therefore writes to FFat:

- `/journal.log` — boots, Wi-Fi failures, watchdog reboots
- `/battery.csv` — battery % and mV at every wake-up (lets you estimate runtime
  without a current meter)

Flash `firmware/journal_view`, then hold a finger in the top-left corner for
1.5 s to toggle between the two files on screen.

## License

MIT
