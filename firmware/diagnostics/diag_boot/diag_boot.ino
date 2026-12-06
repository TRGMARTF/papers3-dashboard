// Capture crash evidence: write boot markers to FFat so they survive reboots.
// Serial is unreliable here (USB-CDC gets re-initialised by M5.begin), so the
// flash filesystem is the only trustworthy channel.
#include <M5Unified.h>
#include <FFat.h>
#include <esp_system.h>
#include <esp_core_dump.h>

static void logLine(const char* s) {
  File f = FFat.open("/boot.log", FILE_APPEND);
  if (f) { f.printf("[%lu] %s\n", (unsigned long)millis(), s); f.close(); }
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 0;            // do NOT re-init Serial inside M5.begin
  M5.begin(cfg);

  Serial.begin(115200);
  delay(1200);

  bool ff = FFat.begin(true);
  Serial.printf("FFat=%d\n", (int)ff);

  logLine("=== boot ===");

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextSize(2);

  // Report reset reason + whether a core dump exists (previous crash)
  esp_reset_reason_t rr = esp_reset_reason();
  d.setCursor(20, 20);  d.printf("reset reason: %d", (int)rr);
  logLine("reset reason logged");

  size_t addr = 0, size = 0;
  esp_core_dump_summary_t summary;
  esp_err_t cd = esp_core_dump_get_summary(&summary);
  d.setCursor(20, 60);
  d.printf("coredump: %s", cd == ESP_OK ? "PRESENT" : "none");

  // PSRAM check (the dashboard allocates 464 KB)
  void* p = ps_malloc((size_t)960 * 484);
  d.setCursor(20, 100);
  d.printf("ps_malloc 464K: %s", p ? "ok" : "FAIL");
  if (p) free(p);

  // Wi-Fi check
  d.setCursor(20, 140);
  d.printf("heap: %u KB", (unsigned)(ESP.getFreeHeap() / 1024));
  d.setCursor(20, 180);
  d.printf("psram: %u KB", (unsigned)(ESP.getFreePsram() / 1024));

  // Dump the log file to the screen so we can read it from a photo
  File f = FFat.open("/boot.log", FILE_READ);
  int line = 0;
  if (f) {
    while (f.available() && line < 8) {
      String s = f.readStringUntil('\n');
      d.setCursor(20, 230 + line * 26);
      d.print(s.substring(0, 60));
      line++;
    }
    f.close();
  }
  Serial.println("setup complete");
}

void loop() { delay(1000); }
