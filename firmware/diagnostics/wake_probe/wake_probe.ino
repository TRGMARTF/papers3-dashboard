// Which RTC-capable pin can act as a user-wakeup source?
// GPIO48 (touch INT) is NOT RTC-capable -> ext0 rejects it.
// Candidates on PaperS3: GPIO0 (LED/backlight pin, also a button on some boards).
// This test reports what the chip accepts and what the pin reads.
#include <M5Unified.h>
#include <esp_sleep.h>

RTC_DATA_ATTR static int bootCount = 0;

static void reportPin(const char* name, int gpio) {
  Serial.printf("  %-8s GPIO%-3d rtc_capable=%s\n", name, gpio,
                esp_sleep_is_valid_wakeup_gpio((gpio_num_t)gpio) ? "YES" : "NO");
}

void setup() {
  Serial.begin(115200);
  delay(300);
  bootCount++;

  esp_sleep_wakeup_cause_t wc = esp_sleep_get_wakeup_cause();
  Serial.printf("\n[BOOT %d] wakeup=%d (%s)\n", bootCount, (int)wc,
                wc == ESP_SLEEP_WAKEUP_TIMER ? "TIMER" :
                wc == ESP_SLEEP_WAKEUP_EXT0 ? "EXT0" :
                wc == ESP_SLEEP_WAKEUP_EXT1 ? "EXT1" :
                wc == ESP_SLEEP_WAKEUP_UNDEFINED ? "POWERON" : "OTHER");

  if (bootCount == 1) {
    Serial.println("RTC-capable candidates on PaperS3:");
    for (int p : {0, 1, 2, 3, 4, 5, 21, 44, 46, 48}) {
      reportPin("pin", p);
    }
    // Read the raw state of the touch INT and the power-hold pin.
    pinMode(48, INPUT);
    pinMode(44, INPUT);
    Serial.printf("  GPIO48 level=%d (touch INT)\n", digitalRead(48));
    Serial.printf("  GPIO44 level=%d (power hold)\n", digitalRead(44));
    Serial.printf("  GPIO0  level=%d (LED/possible button)\n", digitalRead(0));

    if (bootCount >= 3) return;

    // Try ext0 on GPIO0 low. If the API accepts it, a button press can wake us.
    esp_err_t e0 = esp_sleep_enable_ext0_wakeup(GPIO_NUM_0, 0);
    Serial.printf("ext0(GPIO0, low) -> %s\n", esp_err_to_name(e0));
    esp_sleep_enable_timer_wakeup(6ULL * 1000000ULL);
    Serial.println("sleep 6 s; press the side button if there is one");
    Serial.flush();
    delay(100);
    esp_deep_sleep_start();
  }

  Serial.println("awake (boot >= 2)");
}

void loop() { delay(500); }
