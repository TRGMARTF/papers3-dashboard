// Serial-only test: no M5 library involved.
void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("BOOT serial-only");
  Serial.flush();
}

void loop() {
  static uint32_t n = 0;
  Serial.printf("tick %lu\n", (unsigned long)++n);
  Serial.flush();
  delay(1000);
}
