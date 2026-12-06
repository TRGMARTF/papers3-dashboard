// Prove the board can decode a JPEG preview FROM RAM and draw it on e-ink.
// This is the "no server processing" fallback path — worth knowing if it works,
// because then the server can stay dumb.
#include <M5Unified.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "secrets.h"

static const char* IMMICH_KEY = "REDACTED";
static const char* ASSET_ID = "12c9f7a5-86f0-459a-a69e-6a796cc73fcd";

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);

  Serial.println("\n=== on-device JPEG decode test ===");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PSK);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) { delay(250); }
  if (WiFi.status() != WL_CONNECTED) { Serial.println("WIFI FAIL"); return; }
  Serial.printf("wifi ok %s\n", WiFi.localIP().toString().c_str());

  HTTPClient http;
  String url = String("http://YOUR_SERVER_IP:2283/api/assets/") + ASSET_ID + "/thumbnail?size=preview";
  http.begin(url);
  http.addHeader("x-api-key", IMMICH_KEY);
  int code = http.GET();
  int len = http.getSize();
  Serial.printf("GET code=%d len=%d\n", code, len);
  if (code != 200 || len <= 0) { http.end(); return; }

  uint8_t* buf = (uint8_t*)ps_malloc(len);
  if (!buf) { Serial.println("ps_malloc FAIL"); http.end(); return; }

  WiFiClient* stream = http.getStreamPtr();
  size_t got = 0;
  uint32_t s = millis();
  while (got < (size_t)len && millis() - s < 30000) {
    size_t avail = stream->available();
    if (avail) got += stream->readBytes(buf + got, avail);
    else delay(2);
  }
  http.end();
  Serial.printf("buffered %u bytes in %lu ms\n", (unsigned)got, (unsigned long)(millis() - s));

  // Decode + draw. drawJpg on the EPD paints in grayscale via the panel's
  // internal conversion, so contrast is the panel's problem here.
  uint32_t t1 = millis();
  bool ok = d.drawJpg(buf, got, 0, 0, d.width(), d.height());
  uint32_t dt = millis() - t1;
  d.waitDisplay();
  Serial.printf("drawJpg=%s in %lu ms (full refresh included: %lu ms total)\n",
                ok ? "OK" : "FAIL", (unsigned long)dt,
                (unsigned long)(millis() - t1));
  Serial.println("=== done ===");
}

void loop() { delay(1000); }
