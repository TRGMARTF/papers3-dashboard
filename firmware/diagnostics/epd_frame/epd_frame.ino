// Display an 8-bit grayscale raw frame streamed over serial, then report timing.
// Protocol: 4-byte magic "EPD1", then 4-byte little-endian length, then W*H bytes.
// For the smoke test the frame is generated on the host and pushed by a Python helper.
#include <M5Unified.h>

static const uint32_t MAGIC = 0x31445045;  // "EPD1" LE
static uint8_t* frameBuf = nullptr;

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  Serial.begin(115200);
  delay(1500);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  const int W = d.width(), H = d.height();
  Serial.printf("\n=== EPD raw frame receiver ===\n");
  Serial.printf("display %dx%d, expecting %d bytes\n", W, H, W * H);

  // Allocate a full frame in PSRAM (8 MB available, 518 KB needed)
  frameBuf = (uint8_t*)ps_malloc((size_t)W * H);
  if (!frameBuf) {
    Serial.println("FATAL: ps_malloc failed");
    return;
  }
  Serial.printf("frameBuf=%p (PSRAM)\n", frameBuf);
  Serial.println("READY");
}

void loop() {
  if (!frameBuf) { delay(1000); return; }
  auto& d = M5.Display;
  const int W = d.width(), H = d.height();

  // Wait for magic
  if (Serial.available() < 8) { delay(20); return; }
  uint32_t magic = 0, len = 0;
  Serial.readBytes((char*)&magic, 4);
  Serial.readBytes((char*)&len, 4);
  if (magic != MAGIC) {
    Serial.printf("bad magic %08X\n", magic);
    return;
  }
  if (len != (uint32_t)(W * H)) {
    Serial.printf("bad len %u (want %d)\n", len, W * H);
    return;
  }

  uint32_t t0 = millis();
  size_t got = 0;
  while (got < len) {
    size_t remain = len - got;
    size_t chunk = remain < 4096 ? remain : 4096;
    int n = Serial.readBytes(frameBuf + got, (int)chunk);
    if (n <= 0) break;
    got += n;
  }
  uint32_t tRecv = millis() - t0;

  uint32_t t1 = millis();
  // Push as grayscale: M5GFX draw grayscale rows via drawPixel is slow,
  // so use pushImage with 8-bit grayscale (L8) which the EPD panel accepts.
  d.pushImage(0, 0, W, H, (lgfx::grayscale_t*)frameBuf);
  d.waitDisplay();
  uint32_t tDraw = millis() - t1;

  Serial.printf("RECV %u bytes in %lu ms; DRAW+REFRESH %lu ms\n",
                (unsigned)got, (unsigned long)tRecv, (unsigned long)tDraw);
}
