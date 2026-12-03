#include <Arduino.h>

static void show(uint8_t red, uint8_t green, uint8_t blue) {
  digitalWrite(LED_RED, red);
  digitalWrite(LED_GREEN, green);
  digitalWrite(LED_BLUE, blue);
}

void setup() {
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  show(HIGH, HIGH, HIGH);
}

void loop() {
  show(LOW, HIGH, HIGH);
  delay(1000);
  show(HIGH, LOW, HIGH);
  delay(1000);
  show(HIGH, HIGH, LOW);
  delay(1000);
}
