// Measure real e-ink refresh time per epd_mode on Paper S3.
// Result is printed to serial; nothing is assumed.
#include <M5Unified.h>

static uint32_t timeFill(uint8_t mode, const char* label) {
  M5.Display.setEpdMode((epd_mode_t)mode);
  uint32_t t0 = millis();
  M5.Display.fillScreen(TFT_WHITE);
  M5.Display.waitDisplay();
  uint32_t dt = millis() - t0;
  Serial.printf("%-10s fillScreen(white): %5lu ms\n", label, (unsigned long)dt);
  delay(300);
  return dt;
}

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  Serial.println("\n=== EPD timing test ===");
  Serial.printf("panel: %dx%d\n", (int)M5.Display.width(), (int)M5.Display.height());
  Serial.printf("color depth: %d\n", (int)M5.Display.getColorDepth());

  timeFill(epd_mode_t::epd_quality, "quality");
  timeFill(epd_mode_t::epd_text,    "text");
  timeFill(epd_mode_t::epd_fast,    "fast");
  timeFill(epd_mode_t::epd_fastest, "fastest");

  // How long does a grayscale photo-like block take?
  M5.Display.setEpdMode(epd_mode_t::epd_quality);
  uint32_t t0 = millis();
  for (int y = 0; y < 540; y += 20) {
    for (int x = 0; x < 960; x += 20) {
      uint8_t g = (uint8_t)((x * 255) / 960);
      uint16_t c = M5.Display.color565(g, g, g);
      M5.Display.fillRect(x, y, 20, 20, c);
    }
  }
  M5.Display.waitDisplay();
  Serial.printf("quality grayscale gradient: %lu ms\n", (unsigned long)(millis() - t0));

  Serial.println("=== done ===");
}

void loop() {
  delay(1000);
}
