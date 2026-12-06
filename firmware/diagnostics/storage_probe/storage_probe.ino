// Probe storage options on Paper S3: internal FFat partition and SD card.
// Also render Cyrillic from a generated GFXfont to prove RU text works.
#include <M5Unified.h>
#include <FFat.h>
#include <SD.h>
#include "ru_font.h"

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  Serial.println("\n=== storage + cyrillic probe ===");
  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextSize(2);
  d.setCursor(20, 20);
  d.println("storage probe");

  // 1) FFat (internal flash FAT partition)
  bool ff = FFat.begin(true);
  Serial.printf("FFat.begin(): %s\n", ff ? "OK" : "FAIL");
  if (ff) {
    size_t total = FFat.totalBytes();
    size_t used = FFat.usedBytes();
    Serial.printf("FFat total=%u used=%u\n", (unsigned)total, (unsigned)used);
    d.setCursor(20, 50);
    d.printf("FFat: %u KB free", (unsigned)((total - used) / 1024));
    // write/read round-trip
    File f = FFat.open("/probe.txt", FILE_WRITE);
    if (f) { f.print("hello"); f.close(); Serial.println("FFat write: OK"); }
    else Serial.println("FFat write: FAIL");
    Serial.printf("FFat exists: %s\n", FFat.exists("/probe.txt") ? "YES" : "NO");
  }

  // 2) SD
  bool sd = SD.begin();
  Serial.printf("SD.begin(): %s\n", sd ? "OK" : "FAIL");

  // 3) Cyrillic via generated font
  d.setCursor(20, 100);
  d.setFont(&RuFont20);          // generated PAX/GFX font with Cyrillic
  d.setTextSize(1);
  d.println("Привет, мир!");
  d.println("Пн Вт Ср Чт Пт Сб Вс");
  d.println("Неделя 49, декабрь");
  Serial.println("cyrillic via RuFont20: drawn");
  Serial.printf("RuFont20 first=0x%04X last=0x%04X\n", RuFont20.first, RuFont20.last);

  Serial.println("=== done ===");
}

void loop() { delay(1000); }
