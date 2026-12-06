// FFat forensics: why is the journal empty?
// Everything is shown ON SCREEN because USB-CDC is unreliable on this board.
// Tests: partition presence, mount (without formatting!), write+read back.
#include <M5Unified.h>
#include <FFat.h>
#include <esp_partition.h>
#include <esp_system.h>

RTC_DATA_ATTR static uint32_t boots = 0;

static void line(int& y, const char* fmt, ...) {
  auto& d = M5.Display;
  char buf[80];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  d.setCursor(14, y);
  d.print(buf);
  y += 21;
}

void setup() {
  boots++;
  auto cfg = M5.config();
  cfg.serial_baudrate = 0;
  M5.begin(cfg);

  auto& d = M5.Display;
  d.setRotation(1);
  d.setEpdMode(epd_mode_t::epd_quality);
  d.fillScreen(TFT_WHITE);
  d.setTextColor(TFT_BLACK, TFT_WHITE);
  d.setTextSize(2);

  int y = 10;
  line(y, "boot=%u reset=%d", (unsigned)boots, (int)esp_reset_reason());

  // 1. Is the ffat partition in the flashed table?
  const esp_partition_t* p = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_FAT, nullptr);
  if (p) {
    line(y, "part '%s' addr=0x%06X", p->label, (unsigned)p->address);
    line(y, "  size=%u KB", (unsigned)(p->size / 1024));
  } else {
    line(y, "NO ffat PARTITION!");
  }

  // 2. Mount WITHOUT formatting (mountpoint, formatOnFail=false, maxFiles)
  bool mounted = FFat.begin(false);
  line(y, "FFat.begin(false)=%d", (int)mounted);
  if (!mounted) {
    line(y, "mount failed -> trying format");
    mounted = FFat.begin(true);
    line(y, "FFat.begin(true)=%d", (int)mounted);
  }
  if (mounted) {
    line(y, "total=%uKB used=%uKB",
         (unsigned)(FFat.totalBytes() / 1024), (unsigned)(FFat.usedBytes() / 1024));
  }

  // 3. Write+read back in one run: proves the filesystem is writable at all.
  if (mounted) {
    File w = FFat.open("/selftest.txt", FILE_WRITE);
    bool wrote = false;
    if (w) { w.print("hello-ffat"); w.close(); wrote = true; }
    line(y, "write selftest=%d", (int)wrote);

    File r = FFat.open("/selftest.txt", FILE_READ);
    String got;
    if (r) { got = r.readString(); r.close(); }
    line(y, "read back='%s'", got.c_str());

    // 4. List what is actually on the FS
    File root = FFat.open("/");
    int n = 0;
    if (root) {
      File f = root.openNextFile();
      while (f && n < 6) {
        line(y, " %s %uB", f.name(), (unsigned)f.size());
        f = root.openNextFile();
        n++;
      }
      if (n == 0) line(y, " (файлов нет)");
    }
  }
}

void loop() { delay(1000); }
