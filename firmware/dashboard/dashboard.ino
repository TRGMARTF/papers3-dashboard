// Paper S3 dashboard — hybrid sleep, watchdog, persistent battery log.
//
// Hardware facts established by measurement on this unit:
//   * deep sleep + timer wake work; RTC memory survives (reset=DEEPSLEEP)
//   * touch INT (GPIO48) is NOT an RTC pin -> tap cannot wake from deep sleep
//     (ext0 returns ESP_ERR_INVALID_ARG), so we use a short awake window instead
//   * USB-CDC resets the chip when the host opens the port (reset reason 11),
//     and serial output is unreliable — diagnostics go to FFat and the screen
//   * PSRAM has ~6.8 MB free; the 464640-byte frame fits easily
//
// Sleep policy: wake every 30 min, refresh, stay interactive for up to 60 s,
// then deep sleep. Quiet hours 00:00-05:30 show only the photo.
#include <M5Unified.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <FFat.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include "secrets.h"
#include "ru_font20.h"
#include "ru_font28.h"
#include "kitten.h"

static const char* API = API_BASE;
static const int W = 960, H = 540;
static const int TAB_H = 56;
static const int TAB_Y = H - TAB_H;
static const int PHOTO_H = TAB_Y;

// --- timing policy -------------------------------------------------------
static const uint32_t REFRESH_EVERY_SEC = 1800;  // 30 min between wake-ups
static const uint32_t AWAKE_WINDOW_MS   = 60000; // interactive after refresh
static const uint32_t TAP_IDLE_MS       = 45000; // sleep after last tap
static const uint32_t WDT_TIMEOUT_SEC   = 45;    // hardware watchdog

#ifndef DEV_NO_SLEEP
#define DEV_NO_SLEEP 0
#endif

// Quiet hours: 00:00 - 05:30 (photo only)
static const int QUIET_FROM_H = 0;
static const int QUIET_TO_H   = 5;
static const int QUIET_TO_M   = 30;

RTC_DATA_ATTR static uint32_t g_boots = 0;
RTC_DATA_ATTR static int      g_tab = 0;
RTC_DATA_ATTR static uint32_t g_wakeCount = 0;

static bool g_wifiOk = false;
static bool g_apiOk = false;
static bool g_photoOk = false;
static String g_apiError;

static String g_time = "--:--", g_date = "", g_month = "";
static int g_today = 1, g_first_wd = 0, g_days = 31;
static int g_temp = 0, g_tmin = 0, g_tmax = 0, g_hum = 0, g_wind = 0;
static String g_cond = "";
static String g_fc_day[3]; static int g_fc_min[3], g_fc_max[3];

struct DiskRow { String label; int pct; String size_h; String avail_h; bool alarm; };
static DiskRow g_disks[5];
static int g_disk_count = 0;

static uint8_t* g_frame = nullptr;
static bool g_ffatOk = false;

// ------------------------------------------------------------------ logging
// FFat survives deep sleep and reboots, so it is the only reliable channel on
// this board (USB-CDC resets the chip and drops output).
static void journal(const char* fmt, ...) {
  if (!g_ffatOk) return;
  File f = FFat.open("/journal.log", FILE_APPEND);
  if (!f) return;
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  f.printf("%lu | %s\n", (unsigned long)(millis() / 1000), buf);
  // Keep the journal bounded: rotate at ~40 KB.
  if (f.size() > 40000) {
    f.close();
    FFat.remove("/journal.old");
    FFat.rename("/journal.log", "/journal.old");
    return;
  }
  f.close();
}

// Battery history: one line per wake, so autonomy can be judged from the data
// even without a current meter.
static void logBattery(const char* tag) {
  if (!g_ffatOk) return;
  File f = FFat.open("/battery.csv", FILE_APPEND);
  if (!f) return;
  if (f.size() == 0) f.println("boot;uptime_s;percent;millivolt;charging;tag");
  f.printf("%u;%lu;%d;%d;%d;%s\n", (unsigned)g_boots, (unsigned long)(millis() / 1000),
           M5.Power.getBatteryLevel(), M5.Power.getBatteryVoltage(),
           (int)M5.Power.isCharging(), tag);
  if (f.size() > 30000) {
    f.close();
    FFat.remove("/battery.old");
    FFat.rename("/battery.csv", "/battery.old");
    return;
  }
  f.close();
}

// ------------------------------------------------------------------ drawing
static void drawTabs();

static void drawKitten(int cx, int cy) {
  auto& d = M5.Display;
  const int bw = (kitten_sad_W + 7) / 8;
  for (int y = 0; y < kitten_sad_H; y++) {
    for (int x = 0; x < kitten_sad_W; x++) {
      uint8_t b = pgm_read_byte(&kitten_sad[y * bw + (x >> 3)]);
      if (b & (0x80 >> (x & 7))) d.drawPixel(cx + x - kitten_sad_W / 2, cy + y);
    }
  }
}

static void drawErrorCard(const char* title, const char* detail) {
  auto& d = M5.Display;
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.drawRect(60, 40, W - 120, TAB_Y - 70, TFT_BLACK);
  drawKitten(250, 210);
  d.setFont(&RuFont28);
  int tw = d.textWidth(title);
  d.setCursor(520 - tw / 2, 150);
  d.print(title);
  d.setFont(&RuFont20);
  if (detail && detail[0]) {
    int dw = d.textWidth(detail);
    d.setCursor(520 - dw / 2, 210);
    d.print(detail);
  }
  drawTabs();
}

static void drawTabs() {
  auto& d = M5.Display;
  d.fillRect(0, TAB_Y, W, TAB_H, TFT_LIGHTGREY);
  d.drawFastHLine(0, TAB_Y, W, TFT_BLACK);
  const char* labels[3] = {"Погода", "Диски", "Фото"};
  int tw = W / 3;
  d.setFont(&RuFont20);
  for (int i = 0; i < 3; i++) {
    int x0 = i * tw;
    if (i == g_tab) d.drawRect(x0 + 8, TAB_Y + 5, tw - 16, TAB_H - 14, TFT_BLACK);
    int wpx = d.textWidth(labels[i]);
    d.setCursor(x0 + (tw - wpx) / 2, TAB_Y + 12);
    d.print(labels[i]);
  }
}

static void drawBatteryBadge() {
  auto& d = M5.Display;
  int pct = M5.Power.getBatteryLevel();
  bool chg = M5.Power.isCharging();
  d.setFont(&RuFont20);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  char buf[24];
  snprintf(buf, sizeof(buf), "%d%%%s", pct, chg ? "+" : "");
  d.setCursor(W - d.textWidth(buf) - 16, 14);
  d.print(buf);
}

// ------------------------------------------------------------------ network
static bool httpGet(const String& url, String& out, int timeoutMs = 15000) {
  HTTPClient http;
  http.begin(url);
  http.setTimeout(timeoutMs);
  int code = http.GET();
  if (code != 200) {
    g_apiError = String("HTTP ") + code;
    http.end();
    return false;
  }
  out = http.getString();
  http.end();
  return true;
}

static void fetchDisplayData() {
  String body;
  if (!httpGet(String(API) + "/api/display", body, 20000)) return;
  JsonDocument doc;
  if (deserializeJson(doc, body)) return;

  g_time = doc["time"].as<String>();
  int wd = doc["date"]["weekday"] | 0;
  int day = doc["date"]["day"] | 1;
  int mon = doc["date"]["month"] | 1;
  const char* wdn[7] = {"Пн","Вт","Ср","Чт","Пт","Сб","Вс"};
  const char* monn[13] = {"","янв","фев","мар","апр","мая","июн","июл","авг","сен","окт","ноя","дек"};
  g_date = String(wdn[wd % 7]) + ", " + String(day) + " " + monn[mon];
  g_month = doc["calendar"]["month_name"].as<String>() + " " + String(doc["calendar"]["year"] | 0);
  g_today = doc["calendar"]["today_day"] | 1;
  g_first_wd = doc["calendar"]["first_weekday"] | 0;
  g_days = doc["calendar"]["days_in_month"] | 31;

  auto w = doc["weather"];
  g_temp = w["temp_current"] | 0;
  g_tmin = w["temp_min"] | 0;
  g_tmax = w["temp_max"] | 0;
  g_hum = w["humidity"] | 0;
  g_wind = w["wind_speed"] | 0;
  g_cond = w["condition_label"].as<String>();
  for (int i = 0; i < 3; i++) {
    g_fc_day[i] = w["forecast"][i]["day"].as<String>();
    g_fc_min[i] = w["forecast"][i]["min"] | 0;
    g_fc_max[i] = w["forecast"][i]["max"] | 0;
  }
  g_apiOk = true;
}

static void fetchDiskData() {
  String body;
  if (!httpGet(String(API) + "/api/disk", body, 15000)) return;
  JsonDocument doc;
  if (deserializeJson(doc, body)) return;
  g_disk_count = 0;
  int threshold = doc["threshold"] | 80;
  for (JsonObject dk : doc["disks"].as<JsonArray>()) {
    if (g_disk_count >= 5) break;
    g_disks[g_disk_count].label = dk["label"].as<String>();
    g_disks[g_disk_count].pct = dk["use_pct"] | 0;
    g_disks[g_disk_count].size_h = dk["size_h"].as<String>();
    g_disks[g_disk_count].avail_h = dk["avail_h"].as<String>();
    g_disks[g_disk_count].alarm = g_disks[g_disk_count].pct >= threshold;
    g_disk_count++;
  }
  g_apiOk = true;
}

static int fetchFrameData() {
  if (!g_frame) return -1;
  const size_t want = (size_t)W * PHOTO_H;
  HTTPClient http;
  http.begin(String(API) + "/api/photo/frame");
  http.setTimeout(40000);
  int code = http.GET();
  if (code != 200) { http.end(); return code; }
  int len = http.getSize();
  if (len <= 0 || (size_t)len > want) { http.end(); return -2; }
  WiFiClient* s = http.getStreamPtr();
  size_t got = 0;
  uint32_t t0 = millis();
  while (got < (size_t)len && millis() - t0 < 40000) {
    size_t avail = s->available();
    if (avail) got += s->readBytes(g_frame + got, avail);
    else delay(1);
    esp_task_wdt_reset();
  }
  http.end();
  return got == (size_t)len ? 200 : -3;
}

// ------------------------------------------------------------------ screens
static void drawWeather() {
  auto& d = M5.Display;
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);

  d.setFont(&RuFont28);
  d.setCursor(34, 44);   d.print(g_time);
  d.drawFastHLine(34, 84, 266, TFT_BLACK);
  d.setFont(&RuFont20);
  d.setCursor(34, 100);  d.print(g_date);
  d.setCursor(34, 134);  d.print(g_month);

  const char* wd[7] = {"Пн","Вт","Ср","Чт","Пт","Сб","Вс"};
  int cw = 34, ch = 27, gx = 34, headTop = 172, row0 = 30;
  for (int i = 0; i < 7; i++) {
    int wpx = d.textWidth(wd[i]);
    d.setCursor(gx + i * cw + (cw - wpx) / 2, headTop);
    d.print(wd[i]);
  }
  int row = 0, col = g_first_wd;
  for (int day = 1; day <= g_days; day++) {
    int top = headTop + row0 + row * ch;
    if (top + ch > TAB_Y - 6) break;
    int cx = gx + col * cw;
    int wpx = d.textWidth(String(day));
    if (day == g_today) {
      d.fillRect(cx + 3, top + 2, cw - 6, ch - 8, TFT_BLACK);
      d.setTextColor(TFT_WHITE, TFT_BLACK);
      d.setCursor(cx + (cw - wpx) / 2, top); d.print(day);
      d.setTextColor(TFT_BLACK, TFT_WHITE);
    } else {
      d.setCursor(cx + (cw - wpx) / 2, top); d.print(day);
    }
    if (++col > 6) { col = 0; row++; }
  }

  d.drawFastVLine(348, 26, TAB_Y - 50, TFT_DARKGREY);
  d.setFont(&RuFont28);
  d.setCursor(380, 46);  d.printf("%d°", g_temp);
  d.setFont(&RuFont20);
  d.setCursor(380, 100); d.print(g_cond);
  d.setCursor(380, 140); d.printf("влажн. %d%%", g_hum);
  d.setCursor(380, 176); d.printf("ветер %d м/с", g_wind);
  d.setCursor(380, 226); d.printf("сегодня %d° .. %d°", g_tmin, g_tmax);

  d.drawFastVLine(690, 26, TAB_Y - 50, TFT_DARKGREY);
  d.setCursor(716, 40);  d.print("Прогноз");
  for (int i = 0; i < 3; i++) {
    int yy = 96 + i * 68;
    d.setCursor(716, yy); d.print(g_fc_day[i]);
    d.setCursor(774, yy); d.printf("%d°", g_fc_min[i]);
    d.setCursor(828, yy); d.print("..");
    d.setCursor(864, yy); d.printf("%d°", g_fc_max[i]);
    if (i < 2) d.drawFastHLine(716, yy + 40, 218, TFT_LIGHTGREY);
  }
  drawBatteryBadge();
  drawTabs();
}

static void drawDisks() {
  auto& d = M5.Display;
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setFont(&RuFont20);
  d.setCursor(30, 18); d.print("Место на дисках");
  d.drawFastHLine(0, 52, W, TFT_BLACK);

  int top = 66, limit = TAB_Y - 8;
  int rowh = g_disk_count ? (limit - top) / g_disk_count : 74;
  for (int i = 0; i < g_disk_count; i++) {
    int y = top + i * rowh;
    d.setCursor(30, y + 6); d.print(g_disks[i].label);
    int bx = 250, bw = 330, bh = 28;
    d.drawRect(bx, y + 4, bw, bh, TFT_BLACK);
    int inner = (bw - 4) * g_disks[i].pct / 100;
    if (inner > 0) d.fillRect(bx + 2, y + 6, inner, bh - 4, TFT_BLACK);
    if (g_disks[i].alarm) d.drawRect(bx - 4, y, bw + 8, bh + 8, TFT_BLACK);
    d.setCursor(596, y + 6); d.printf("%d%%", g_disks[i].pct);
    d.setCursor(690, y + 6);
    d.printf("%s своб. из %s", g_disks[i].avail_h.c_str(), g_disks[i].size_h.c_str());
    if (i < g_disk_count - 1) d.drawFastHLine(30, y + rowh - 12, W - 60, TFT_LIGHTGREY);
  }
  drawBatteryBadge();
  drawTabs();
}

static void drawPhoto() {
  auto& d = M5.Display;
  if (g_photoOk && g_frame) {
    d.pushImage(0, 0, W, PHOTO_H, (lgfx::grayscale_t*)g_frame);
  } else {
    drawErrorCard("Нет фото", "Immich недоступен");
    return;
  }
  drawBatteryBadge();
  drawTabs();
}

static void drawCurrentTab() {
  if (g_tab == 0) drawWeather();
  else if (g_tab == 1) drawDisks();
  else drawPhoto();
}

// ------------------------------------------------------------------ wifi
static bool connectWifi(uint32_t timeoutMs = 20000) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PSK);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) {
    delay(200);
    esp_task_wdt_reset();
  }
  g_wifiOk = (WiFi.status() == WL_CONNECTED);
  return g_wifiOk;
}

// ------------------------------------------------------------------ sleep
static bool clockValid() {
  auto dt = M5.Rtc.getDateTime();
  return dt.date.year >= 2024 && dt.date.year <= 2100;
}

static bool inQuietHours() {
  if (!clockValid()) return false;
  auto dt = M5.Rtc.getDateTime();
  int h = dt.time.hours, m = dt.time.minutes;
  if (h == QUIET_FROM_H) return true;                 // 00:xx
  if (h > QUIET_FROM_H && h < QUIET_TO_H) return true;
  if (h == QUIET_TO_H) return m < QUIET_TO_M;         // 05:00-05:29
  return false;
}

static void goToSleep(uint32_t seconds) {
  if (DEV_NO_SLEEP) return;
  journal("sleep %us", (unsigned)seconds);
  logBattery("presleep");
  M5.Display.waitDisplay();
  esp_task_wdt_delete(NULL);
  esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
  WiFi.disconnect(true);
  delay(50);
  esp_deep_sleep_start();
}

// ------------------------------------------------------------------ setup
void setup() {
  g_boots++;
  g_wakeCount++;

  auto cfg = M5.config();
  cfg.serial_baudrate = 0;          // M5.begin must not re-init USB-CDC
  M5.begin(cfg);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.setTextColor(TFT_BLACK, TFT_WHITE);

  // Mount WITHOUT formatting: FFat.begin(true) formats on failure, which on
  // this board wiped the journal on every boot (that is why it looked empty).
  // The partition is confirmed present at 0x610000 (10 MB) and writable.
  g_ffatOk = FFat.begin(false);
  if (!g_ffatOk) {
    journal("FFat mount failed (journal disabled)");
  }
  journal("=== boot %u cause=%d ===", (unsigned)g_boots,
          (int)esp_sleep_get_wakeup_cause());

  // Hardware watchdog: if any stage hangs, reboot instead of freezing.
  // ESP-IDF v5 takes a config struct (the old (timeout, panic) form is gone).
  esp_task_wdt_config_t wdt_cfg = {
    .timeout_ms = WDT_TIMEOUT_SEC * 1000,
    .idle_core_mask = 0,
    .trigger_panic = true,
  };
  esp_task_wdt_init(&wdt_cfg);
  esp_task_wdt_add(NULL);

  g_frame = (uint8_t*)ps_malloc((size_t)W * PHOTO_H);
  if (!g_frame) {
    journal("PSRAM alloc failed");
    drawErrorCard("Нет памяти", "PSRAM недоступна");
    goToSleep(300);
    return;
  }

  logBattery("boot");

  // ---- quiet hours: photo only
  if (inQuietHours()) {
    journal("quiet hours");
    if (connectWifi(15000)) {
      g_photoOk = (fetchFrameData() == 200);
    }
    g_tab = 2;
    if (g_photoOk) {
      d.pushImage(0, 0, W, PHOTO_H, (lgfx::grayscale_t*)g_frame);
      drawTabs();
    } else {
      drawErrorCard(g_wifiOk ? "Нет фото" : "Нет Wi-Fi",
                    g_wifiOk ? "Immich недоступен" : "проверьте сеть");
    }
    goToSleep(REFRESH_EVERY_SEC);
    return;
  }

  // ---- normal wake
  if (!connectWifi(20000)) {
    journal("wifi failed");
    drawErrorCard("Нет Wi-Fi", "проверьте сеть");
    logBattery("wifi_fail");
    goToSleep(600);
    return;
  }
  journal("wifi ok %s", WiFi.localIP().toString().c_str());

  fetchDisplayData();
  fetchDiskData();
  g_photoOk = (fetchFrameData() == 200);
  journal("fetch: api=%d photo=%d", (int)g_apiOk, (int)g_photoOk);

  if (!g_apiOk) {
    drawErrorCard("Сервер недоступен", g_apiError.c_str());
    logBattery("api_fail");
    goToSleep(300);
    return;
  }

  drawCurrentTab();
}

// ------------------------------------------------------------------ loop
void loop() {
  esp_task_wdt_reset();
  M5.update();

  static bool wasPressed = false;
  static uint32_t lastTap = 0;
  static uint32_t awakeSince = 0;
  static uint32_t lastRefresh = 0;
  static bool initDone = false;

  if (!initDone) {
    awakeSince = millis();
    lastTap = millis();
    lastRefresh = millis();
    initDone = true;
  }

  auto t = M5.Touch.getDetail();
  if (t.isPressed() && !wasPressed) {
    lastTap = millis();
    if (t.y >= TAB_Y) {
      int nt = t.x / (W / 3);
      nt = nt < 0 ? 0 : (nt > 2 ? 2 : nt);
      if (nt != g_tab) {
        g_tab = nt;
        drawCurrentTab();
        journal("tab %d", g_tab);
      }
    }
  }
  wasPressed = t.isPressed();

  uint32_t now = millis();

  // Long awake sessions (dev) re-fetch data periodically.
  if (now - lastRefresh > 300000UL) {
    lastRefresh = now;
    if (connectWifi(15000)) {
      fetchDisplayData();
      fetchDiskData();
      g_photoOk = (fetchFrameData() == 200);
      drawCurrentTab();
    }
  }

  bool windowOver = (now - awakeSince) > AWAKE_WINDOW_MS;
  bool tapIdle = (now - lastTap) > TAP_IDLE_MS;
  if (windowOver && tapIdle) {
    goToSleep(REFRESH_EVERY_SEC);
  }
  delay(40);
}
