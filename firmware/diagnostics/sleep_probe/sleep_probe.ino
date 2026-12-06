// Why does deep sleep behave like a power cycle?
// Hypothesis: PaperS3 holds power via GPIO44 (active LOW). GPIO44 is NOT an
// RTC GPIO (RTC-capable are 0..21), so during deep sleep the hold is released
// and the board powers off entirely — RTC memory is lost, cause reads 0.
#include <M5Unified.h>
#include <esp_sleep.h>
#include <esp_system.h>

RTC_DATA_ATTR static int bootCount = 0;
RTC_DATA_ATTR static uint32_t magic = 0;

static const char* resetName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "UNKNOWN";
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);

  esp_reset_reason_t rr = esp_reset_reason();
  esp_sleep_wakeup_cause_t wc = esp_sleep_get_wakeup_cause();

  bool rtcKept = (magic == 0xC0FFEE);
  Serial.printf("\n[BOOT n=%d] reset=%s(%d) wakeup=%d rtcKept=%d\n",
                bootCount, resetName(rr), (int)rr, (int)wc, (int)rtcKept);
  Serial.printf("  GPIO44 RTC-capable? %s\n",
                esp_sleep_is_valid_wakeup_gpio(GPIO_NUM_44) ? "YES" : "NO");
  Serial.printf("  GPIO0  RTC-capable? %s\n",
                esp_sleep_is_valid_wakeup_gpio(GPIO_NUM_0) ? "YES" : "NO");
  Serial.flush();

  bootCount++;
  magic = 0xC0FFEE;

  if (bootCount >= 4) {
    Serial.println("stopping; will not sleep again");
    return;
  }

  // Test 1: plain deep sleep, no display init (isolate power management)
  Serial.println("entering deep sleep 5 s (no M5.begin)...");
  Serial.flush();
  esp_sleep_enable_timer_wakeup(5ULL * 1000000ULL);
  esp_deep_sleep_start();
}

void loop() {}
