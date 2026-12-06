// Hide-and-seek: touch the top-left corner for 3 s to show the journal.
// Because USB-CDC is unreliable on this board, the journal is rendered ON SCREEN
// for a photo. This is the diagnostic channel that actually works.
#include <M5Unified.h>
#include <FFat.h>
#include "ru_font20.h"

// Cyrillic needs our generated bitmap font; the built-in one is ASCII-only
// (the first attempt showed "JOURNAL ( )" with the Russian part missing).
static void safePrint(const String& s) {
  M5.Display.print(s);
}

static void showFile(const char* path, const char* title) {
  auto& d = M5.Display;
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setFont(&RuFont20);
  d.setCursor(20, 18);
  safePrint(String(title));

  File f = FFat.open(path, FILE_READ);
  if (!f) {
    d.setCursor(20, 56);
    safePrint(String("(no file) / (net faila)"));
    return;
  }
  int y = 56;
  int shown = 0;
  size_t sz = f.size();
  if (sz > 4000) f.seek(sz - 4000);
  while (f.available() && y < 470) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;
    if (line.length() > 46) line = line.substring(0, 46);
    d.setCursor(20, y);
    safePrint(line);
    y += 24;
    shown++;
  }
  f.close();
  d.setCursor(20, 494);
  d.printf("(%d lines, %u bytes)", shown, (unsigned)sz);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 0;
  M5.begin(cfg);
  FFat.begin(false);          // never format: that erased the journal before

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);

  showFile("/journal.log", "JOURNAL");
}

void loop() {
  M5.update();
  auto t = M5.Touch.getDetail();
  static bool wasPressed = false;
  static uint32_t holdStart = 0;

  if (t.isPressed()) {
    if (!wasPressed) holdStart = millis();
    if (t.x < 200 && t.y < 120 && millis() - holdStart > 1500) {
      static int view = 0;
      view = (view + 1) % 2;
      if (view == 0) showFile("/journal.log", "JOURNAL");
      else showFile("/battery.csv", "BATTERY");
      holdStart = millis();
    }
  }
  wasPressed = t.isPressed();
  delay(40);
}
