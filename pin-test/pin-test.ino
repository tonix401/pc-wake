// Wiring test: toggles PIN_PWR every second, forever.
#ifndef PIN_PWR
#define PIN_PWR 2
#endif

void setup() {
  digitalWrite(PIN_PWR, LOW);
  pinMode(PIN_PWR, OUTPUT);
  Serial.begin(115200);
}

void loop() {
  digitalWrite(PIN_PWR, HIGH);
  Serial.printf("pin %d HIGH\n", PIN_PWR);
  delay(1000);
  digitalWrite(PIN_PWR, LOW);
  Serial.printf("pin %d LOW\n", PIN_PWR);
  delay(1000);
}
