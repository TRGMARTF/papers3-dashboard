// Minimal check: does serial still work, and does M5.begin() hang?
#include <M5Unified.h>

void setup() {
  Serial.begin(115200);
  delay(2500);                     // let USB-CDC attach before anything else
  Serial.println("\n=== serial alive ===");
  Serial.flush();

  Serial.println("calling M5.begin()...");
  Serial.flush();
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.println("M5.begin() returned");
  Serial.flush();

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextSize(3);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setCursor(30, 40);
  d.print("SERIAL OK");

  auto dt = M5.Rtc.getDateTime();
  Serial.printf("RTC %04d-%02d-%02d %02d:%02d\n",
                dt.date.year, dt.date.month, dt.date.date,
                dt.time.hours, dt.time.minutes);
  Serial.flush();
}

void loop() {
  static uint32_t n = 0;
  Serial.printf("tick %u heap=%u\n", (unsigned)++n, (unsigned)ESP.getFreeHeap());
  Serial.flush();
  delay(2000);
}
