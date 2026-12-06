// Measure the things that decide the architecture:
//   - RTC (BM8563) usable as a clock without NTP?
//   - battery voltage / level
//   - touch working (tabs need it)
//   - partial vs full refresh cost (does the UI flicker on every update?)
#include <M5Unified.h>
#include "ru_font28.h"

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setFont(&RuFont28);
  d.setTextColor(TFT_BLACK, TFT_WHITE);

  Serial.println("\n=== system probe ===");

  // RTC
  auto dt = M5.Rtc.getDateTime();
  Serial.printf("RTC: %04d-%02d-%02d %02d:%02d:%02d\n",
                dt.date.year, dt.date.month, dt.date.date,
                dt.time.hours, dt.time.minutes, dt.time.seconds);
  d.setCursor(30, 60);
  d.printf("%02d:%02d", dt.time.hours, dt.time.minutes);

  // Battery
  int lvl = M5.Power.getBatteryLevel();
  int mv = M5.Power.getBatteryVoltage();
  bool charging = M5.Power.isCharging();
  Serial.printf("battery: %d%% %d mV charging=%d\n", lvl, mv, (int)charging);
  d.setCursor(30, 110);
  d.printf("Батарея %d%%", lvl);

  // Touch
  auto t = M5.Touch.getDetail();
  Serial.printf("touch: x=%d y=%d pressed=%d count=%d\n",
                t.x, t.y, (int)t.isPressed(), (int)M5.Touch.getCount());

  // Full refresh cost
  uint32_t t0 = millis();
  d.fillScreen(TFT_WHITE);
  d.waitDisplay();
  uint32_t tFull = millis() - t0;

  // Partial refresh cost: only a small right-hand block
  d.setEpdMode(epd_mode_t::epd_fast);
  t0 = millis();
  d.fillRect(700, 300, 240, 200, TFT_BLACK);
  d.display(700, 300, 240, 200);
  d.waitDisplay();
  uint32_t tPartial = millis() - t0;

  Serial.printf("full refresh   : %lu ms\n", (unsigned long)tFull);
  Serial.printf("partial refresh: %lu ms (240x200)\n", (unsigned long)tPartial);

  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setCursor(30, 60);
  d.setFont(&RuFont28);
  d.print("Готово");
  d.setCursor(30, 140);
  d.print("Нажми экран");
  Serial.println("=== done ===");
}

void loop() {
  M5.update();
  auto t = M5.Touch.getDetail();
  static bool wasPressed = false;
  if (t.isPressed() && !wasPressed) {
    Serial.printf("TAP at %d,%d\n", t.x, t.y);
    M5.Display.setCursor(30, 220);
    M5.Display.setFont(&RuFont28);
    M5.Display.printf("Тап %d,%d   ", t.x, t.y);
  }
  wasPressed = t.isPressed();
  delay(50);
}
