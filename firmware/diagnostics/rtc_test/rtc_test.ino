// Can the RTC be set and does it keep time? Critical for battery operation:
// if the RTC holds, the board can sleep and still know the time.
#include <M5Unified.h>

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n=== RTC test ===");

  auto before = M5.Rtc.getDateTime();
  Serial.printf("before set: %04d-%02d-%02d %02d:%02d:%02d\n",
                before.date.year, before.date.month, before.date.date,
                before.time.hours, before.time.minutes, before.time.seconds);

  // Set a known time, then read back immediately
  m5::rtc_datetime_t dt = {};
  dt.date.year = 2026; dt.date.month = 12; dt.date.date = 6;
  dt.time.hours = 11;  dt.time.minutes = 20; dt.time.seconds = 0;
  dt.date.weekDay = 6;
  M5.Rtc.setDateTime(dt);
  delay(100);

  auto now = M5.Rtc.getDateTime();
  Serial.printf("after set : %04d-%02d-%02d %02d:%02d:%02d\n",
                now.date.year, now.date.month, now.date.date,
                now.time.hours, now.time.minutes, now.time.seconds);

  bool valid = (now.date.year >= 2024 && now.date.year <= 2100);
  Serial.printf("RTC valid : %s\n", valid ? "YES" : "NO");

  // Does it tick?
  delay(3000);
  auto after = M5.Rtc.getDateTime();
  int delta = (after.time.seconds - now.time.seconds + 60) % 60;
  Serial.printf("after 3s  : %02d:%02d:%02d (delta=%ds) %s\n",
                after.time.hours, after.time.minutes, after.time.seconds,
                delta, (delta >= 2 && delta <= 5) ? "TICKING" : "NOT TICKING");

  // Temperature sensor on BM8563? (PaperS3 has one on some models)
  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextSize(3);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setCursor(30, 40);
  d.printf("RTC %s", valid ? "OK" : "FAIL");
  d.setCursor(30, 100);
  d.printf("%02d:%02d:%02d", now.time.hours, now.time.minutes, now.time.seconds);
  Serial.println("=== done ===");
}

void loop() { delay(1000); }
