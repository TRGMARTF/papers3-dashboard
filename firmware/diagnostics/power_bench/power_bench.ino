// Power benchmark: what actually costs energy, measured without a multimeter.
//
// Honest limitation discovered while designing this: a 1800 mAh pack drained by
// ~1 mA in deep sleep loses about 0.17 mAh in 10 minutes — that is far below the
// ADC's voltage resolution, so SLEEP current cannot be measured this way. Only
// the active states draw enough to see a voltage delta in a short window.
//
// Therefore:
//   * this sketch measures relative cost of ACTIVE states (display refresh,
//     Wi-Fi transfer) by comparing voltage drop over identical windows;
//   * the end-to-end "how many days" answer comes from the production firmware's
//     /battery.csv over real days, not from this sketch.
//
// Results append to /power.csv and are shown on screen.
#include <M5Unified.h>
#include <FFat.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "secrets.h"

static const uint32_t WINDOW_MS = 300000;   // 5 min per stage (active only)
static bool g_ffat = false;

static void logLine(const char* fmt, ...) {
  if (!g_ffat) return;
  File f = FFat.open("/power.csv", FILE_APPEND);
  if (!f) return;
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  f.printf("%s\n", buf);
  f.close();
}

static void showLine(int& y, const char* fmt, ...) {
  auto& d = M5.Display;
  char buf[90];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  d.setCursor(12, y);
  d.print(buf);
  y += 24;
}

static int16_t mv() { return M5.Power.getBatteryVoltage(); }

// Stage runner: performs `work` for WINDOW_MS, reports voltage delta.
static void runStage(const char* name, void (*work)(uint32_t)) {
  int16_t v0 = mv();
  uint32_t t0 = millis();
  while (millis() - t0 < WINDOW_MS) {
    work(millis() - t0);
    delay(10);
  }
  int16_t v1 = mv();
  int dv = (int)v0 - (int)v1;              // positive: dropped
  logLine("%s;v0=%d;v1=%d;dv_mV=%d;window_s=%u",
          name, (int)v0, (int)v1, dv, (unsigned)(WINDOW_MS / 1000));
}

// --- work functions -------------------------------------------------------
static void workIdle(uint32_t) { delay(50); }

static void workDisplay(uint32_t t) {
  // Full-quality refresh is the expensive path; do one every ~3 s.
  static uint32_t last = 0;
  if (t - last > 3000) {
    last = t;
    M5.Display.setEpdMode(epd_mode_t::epd_quality);
    M5.Display.fillScreen((t / 3000) % 2 ? TFT_WHITE : TFT_BLACK);
    M5.Display.waitDisplay();
  }
}

static void workWifi(uint32_t t) {
  // Pull the frame repeatedly: this is the real transfer cost.
  static uint32_t last = 0;
  static uint8_t* buf = nullptr;
  if (!buf) buf = (uint8_t*)ps_malloc(960UL * 484UL);
  if (!buf) return;
  if (t - last < 20000) return;
  last = t;

  HTTPClient http;
  http.begin(String(API_BASE) + "/api/photo/frame");
  http.setTimeout(20000);
  int code = http.GET();
  if (code == 200) {
    int len = http.getSize();
    if (len > 0 && (size_t)len <= 960UL * 484UL) {
      WiFiClient* s = http.getStreamPtr();
      size_t got = 0;
      uint32_t s0 = millis();
      while (got < (size_t)len && millis() - s0 < 20000) {
        size_t a = s->available();
        if (a) {
          size_t chunk = (a > (size_t)len - got) ? (size_t)len - got : a;
          got += s->readBytes(buf + got, chunk);
        } else {
          delay(1);
        }
      }
    }
  }
  http.end();
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 0;
  M5.begin(cfg);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextSize(2);

  g_ffat = FFat.begin(false);
  int y = 12;
  showLine(y, "POWER BENCH");
  showLine(y, "start %d mV, %d%%", (int)mv(), (int)M5.Power.getBatteryLevel());

  if (M5.Power.isCharging()) {
    showLine(y, "");
    showLine(y, "ON USB POWER -- unplug to measure!");
  }

  // 1) idle
  showLine(y, "stage: idle");
  runStage("idle", workIdle);
  showLine(y, "idle done: %d mV", (int)mv());

  // 2) display refreshes
  showLine(y, "stage: display");
  runStage("display", workDisplay);
  showLine(y, "display done: %d mV", (int)mv());

  // 3) wifi + frame transfer
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PSK);
  uint32_t w0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - w0 < 20000) delay(200);

  showLine(y, "stage: wifi");
  runStage("wifi", workWifi);
  showLine(y, "wifi done: %d mV", (int)mv());

  showLine(y, "");
  showLine(y, "DONE -- see /power.csv");
  logLine("done;level=%d", (int)M5.Power.getBatteryLevel());
}

void loop() { delay(1000); }
