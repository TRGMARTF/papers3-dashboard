// Pull a ready 960x540 8-bit grayscale frame over Wi-Fi and paint it on the panel.
// This is the architecture the user chose: the SERVER prepares pixels, the board
// only transports and displays them.
#include <M5Unified.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "secrets.h"

static const char* FRAME_URL = "http://YOUR_SERVER_IP:8088/frame.raw";

static uint8_t* buf = nullptr;
static size_t   bufLen = 0;

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  const int W = d.width(), H = d.height();
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextSize(2);
  d.setCursor(20, 20);
  d.println("pulling frame...");

  Serial.println("\n=== pull prepared frame ===");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PSK);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) delay(250);
  if (WiFi.status() != WL_CONNECTED) { Serial.println("WIFI FAIL"); return; }
  Serial.printf("wifi %s rssi=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());

  bufLen = (size_t)W * H;
  buf = (uint8_t*)ps_malloc(bufLen);
  if (!buf) { Serial.println("ps_malloc FAIL"); return; }

  HTTPClient http;
  http.begin(FRAME_URL);
  uint32_t s = millis();
  int code = http.GET();
  uint32_t tHead = millis() - s;
  int len = http.getSize();
  Serial.printf("GET code=%d len=%d header=%lu ms\n", code, len, (unsigned long)tHead);
  if (code != 200 || len <= 0 || (size_t)len != bufLen) {
    Serial.printf("unexpected size (want %u)\n", (unsigned)bufLen);
    http.end();
    return;
  }

  WiFiClient* stream = http.getStreamPtr();
  size_t got = 0;
  uint32_t s2 = millis();
  while (got < bufLen && millis() - s2 < 30000) {
    size_t avail = stream->available();
    if (avail) got += stream->readBytes(buf + got, avail);
    else delay(1);
  }
  uint32_t tBody = millis() - s2;
  http.end();
  float kbps = tBody ? (got / 1024.0f) / (tBody / 1000.0f) : 0;
  Serial.printf("frame %u bytes in %lu ms (%.0f KB/s)\n",
                (unsigned)got, (unsigned long)tBody, kbps);

  // Paint. The EPD panel takes grayscale via pushImage with grayscale_t.
  uint32_t t2 = millis();
  d.pushImage(0, 0, W, H, (lgfx::grayscale_t*)buf);
  d.waitDisplay();
  uint32_t tDraw = millis() - t2;
  Serial.printf("draw+refresh %lu ms\n", (unsigned long)tDraw);
  Serial.printf("TOTAL %lu ms (%.1f s)\n", (unsigned long)(millis() - t0), (millis() - t0) / 1000.0f);
  Serial.println("=== done ===");
}

void loop() { delay(1000); }
