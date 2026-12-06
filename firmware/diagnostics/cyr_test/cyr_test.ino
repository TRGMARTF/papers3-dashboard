// Cyrillic + TTF runtime font test on Paper S3.
// Two strategies are tested:
//   1) SD card TTF loaded via M5GFX loadFont(path, ft_ttf)
//   2) Built-in GFX serial font (ASCII only) as a control
// Everything is reported over serial; if SD is absent the test says so.
#include <M5Unified.h>
#include <SD.h>

static void tryDraw(const char* what, bool ok) {
  Serial.printf("  %-28s %s\n", what, ok ? "OK" : "FAIL");
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  Serial.println("\n=== Cyrillic / TTF test ===");
  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);

  // 1) SD card present?
  bool sdOk = SD.begin();
  Serial.printf("SD.begin(): %s\n", sdOk ? "OK" : "FAIL");
  if (sdOk) {
    Serial.printf("SD size: %llu MB\n", (unsigned long long)(SD.cardSize() / (1024ULL * 1024ULL)));
    d.setTextSize(2);
    d.setCursor(20, 20);
    d.println("SD: OK");
  } else {
    d.setTextSize(2);
    d.setCursor(20, 20);
    d.println("SD: FAIL");
  }

  // 2) Built-in font with Russian text (expected to be garbage/missing glyphs)
  d.setTextSize(3);
  d.setCursor(20, 80);
  d.println("\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82");  // "Привет" UTF-8
  Serial.println("drew UTF-8 Cyrillic with builtin font");

  // 3) TTF from SD, if a file is present
  if (sdOk) {
    const char* paths[] = {"/fonts/DejaVuSans.ttf", "/DejaVuSans.ttf", "/fonts/arial.ttf", "/arial.ttf"};
    bool loaded = false;
    for (auto p : paths) {
      if (!SD.exists(p)) continue;
      Serial.printf("found %s, loading...\n", p);
      loaded = d.loadFont(p, lgfx::v1::IFont::font_type_t::ft_ttf);
      Serial.printf("loadFont(%s) -> %s\n", p, loaded ? "OK" : "FAIL");
      if (loaded) break;
    }
    tryDraw("TTF loaded from SD", loaded);
    if (loaded) {
      d.setFont(&fonts::Font0);   // reset before swapping
      d.setTextSize(3);
      d.setCursor(20, 180);
      d.println("\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xD0\xBC\xD0\xB8\xD1\x80!");
      Serial.println("drew Cyrillic with TTF");
    }
  } else {
    Serial.println("no SD -> cannot test TTF path");
  }

  Serial.println("=== test done ===");
}

void loop() {
  delay(1000);
}
