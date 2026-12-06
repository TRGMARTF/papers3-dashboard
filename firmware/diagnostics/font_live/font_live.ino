// Verify the 1bpp Cyrillic font on the real panel.
// Draws fixed reference marks so the photo can be checked against expectations:
//   - a black frame (proves the whole panel updates)
//   - a diagonal-free text block in RuFont28
//   - the same text in RuFont20 (proves per-glyph offsets)
// Serial prints the exact strings drawn, so no claim is made that isn't drawn.
#include <M5Unified.h>
#include "ru_font20.h"
#include "ru_font28.h"

static const char* L1 = "Привет, мир!";
static const char* L2 = "Пн Вт Ср Чт Пт Сб Вс";
static const char* L3 = "Занято 551 ГБ";
static const char* L4 = "Свободно 319 ГБ";
static const char* L5 = "Погода: -5 C, снег";
static const char* L6 = "Декабрь 2026";

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);

  // Reference frame: 4px black border. If this is missing, nothing rendered.
  d.drawRect(0, 0, d.width(), d.height(), TFT_BLACK);
  d.drawRect(1, 1, d.width() - 2, d.height() - 2, TFT_BLACK);

  d.setTextColor(TFT_BLACK, TFT_WHITE);

  // Big font
  d.setFont(&RuFont28);
  d.setCursor(30, 100);
  d.print(L1);

  d.setCursor(30, 160);
  d.print(L2);

  // Smaller font
  d.setFont(&RuFont20);
  d.setCursor(30, 240);
  d.print(L3);
  d.setCursor(30, 275);
  d.print(L4);
  d.setCursor(30, 310);
  d.print(L5);
  d.setCursor(30, 345);
  d.print(L6);

  Serial.println("=== font rendering test ===");
  Serial.printf("drawn L1: %s\n", L1);
  Serial.printf("drawn L2: %s\n", L2);
  Serial.printf("drawn L3: %s\n", L3);
  Serial.printf("drawn L4: %s\n", L4);
  Serial.printf("drawn L5: %s\n", L5);
  Serial.printf("drawn L6: %s\n", L6);
  Serial.printf("RuFont28 first=0x%04X last=0x%04X yAdv=%d\n",
                RuFont28.first, RuFont28.last, RuFont28.yAdvance);
  Serial.printf("RuFont20 first=0x%04X last=0x%04X yAdv=%d\n",
                RuFont20.first, RuFont20.last, RuFont20.yAdvance);
  Serial.println("=== expect 6 Russian lines + black border ===");
}

void loop() { delay(1000); }
