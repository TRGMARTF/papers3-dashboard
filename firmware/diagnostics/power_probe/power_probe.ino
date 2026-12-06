// Can the board measure its own current draw?
// M5Unified exposes getBatteryCurrent(); on Paper S3 the battery sense is a
// plain ADC divider (GPIO3), so current may be unavailable or always zero.
// This test reports what the API actually returns and how it behaves.
#include <M5Unified.h>

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 0;
  M5.begin(cfg);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setFont(&fonts::Font2);

  int y = 10;
  d.setCursor(10, y); d.print("BATTERY / CURRENT SENSOR TEST"); y += 30;

  // Read several times: a real sensor varies a little, a dummy returns constant.
  int16_t v[5]; int32_t c[5]; int32_t lv[5];
  for (int i = 0; i < 5; i++) {
    v[i]  = M5.Power.getBatteryVoltage();
    c[i]  = M5.Power.getBatteryCurrent();
    lv[i] = M5.Power.getBatteryLevel();
    delay(250);
  }

  d.setCursor(10, y); d.printf("voltage mV: %d %d %d %d %d", v[0], v[1], v[2], v[3], v[4]); y += 24;
  d.setCursor(10, y); d.printf("current  : %d %d %d %d %d", (int)c[0], (int)c[1], (int)c[2], (int)c[3], (int)c[4]); y += 24;
  d.setCursor(10, y); d.printf("level   %%: %d %d %d %d %d", (int)lv[0], (int)lv[1], (int)lv[2], (int)lv[3], (int)lv[4]); y += 30;

  bool varying = false;
  for (int i = 1; i < 5; i++) {
    if (c[i] != c[0]) varying = true;
  }
  d.setCursor(10, y); d.printf("current varies: %s", varying ? "YES" : "NO"); y += 24;
  d.setCursor(10, y); d.printf("charging: %d", (int)M5.Power.isCharging()); y += 24;
  d.setCursor(10, y); d.printf("vbus mV : %d", (int)M5.Power.getVBUSVoltage()); y += 34;

  // Rough runtime estimate from level alone (belt and braces, very crude)
  d.setCursor(10, y); d.print("--- estimates ---"); y += 26;
  int lvl = M5.Power.getBatteryLevel();
  d.setCursor(10, y);
  if (lvl > 0) d.printf("at this rate, unknown without logging");
  else d.print("battery level unavailable");
}

void loop() { delay(2000); }
