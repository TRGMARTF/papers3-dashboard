// Wi-Fi + LAN throughput test.
// Proves: the board joins the network, reaches the server, and how fast it can
// pull a real 310 KB Immich preview (deciding factor for tab 3 architecture).
#include <M5Unified.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "secrets.h"

static const char* IMMICH_KEY = "REDACTED";
// A known asset from the album, resolved offline beforehand.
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
  d.setTextSize(2);

  Serial.println("\n=== wifi / lan test ===");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PSK);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 25000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("WIFI FAILED status=%d\n", (int)WiFi.status());
    d.setCursor(20, 20); d.println("WiFi: FAIL");
    return;
  }

  Serial.printf("connected %s rssi=%d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  d.setCursor(20, 20);
  d.printf("IP: %s\n", WiFi.localIP().toString().c_str());
  d.printf("RSSI: %d dBm\n", WiFi.RSSI());

  // 1) disk API (small JSON)
  {
    HTTPClient http;
    http.begin("http://YOUR_SERVER_IP:5000/disk_space");
    uint32_t s = millis();
    int code = http.GET();
    uint32_t dt = millis() - s;
    Serial.printf("disk_space code=%d len=%d %lu ms\n", code, http.getSize(), (unsigned long)dt);
    http.end();
  }

  // 2) Immich preview (310 KB) — the real photo payload
  {
    HTTPClient http;
    String url = String("http://YOUR_SERVER_IP:2283/api/assets/") + ASSET_ID + "/thumbnail?size=preview";
    http.begin(url);
    http.addHeader("x-api-key", IMMICH_KEY);
    uint32_t s = millis();
    int code = http.GET();
    uint32_t dtHead = millis() - s;
    int len = http.getSize();
    Serial.printf("immich preview code=%d len=%d header=%lu ms\n", code, len, (unsigned long)dtHead);
    if (code == 200) {
      uint8_t* buf = (uint8_t*)ps_malloc(len > 0 ? len : 400000);
      if (buf) {
        WiFiClient* stream = http.getStreamPtr();
        size_t got = 0;
        uint32_t s2 = millis();
        while (got < (size_t)len && millis() - s2 < 30000) {
          size_t avail = stream->available();
          if (avail) {
            int r = stream->readBytes(buf + got, avail);
            got += r;
          } else {
            delay(2);
          }
        }
        uint32_t dtBody = millis() - s2;
        float kbps = (dtBody > 0) ? (got / 1024.0f) / (dtBody / 1000.0f) : 0;
        Serial.printf("downloaded %u bytes in %lu ms (%.0f KB/s) magic=%02X%02X\n",
                      (unsigned)got, (unsigned long)dtBody, kbps, buf[0], buf[1]);
        d.printf("Immich: %u KB\n%lu ms (%.0f KB/s)\n",
                 (unsigned)(got / 1024), (unsigned long)dtBody, kbps);
        free(buf);
      } else {
        Serial.println("ps_malloc failed");
      }
    }
    http.end();
  }

  Serial.println("=== done ===");
}

void loop() { delay(1000); }
