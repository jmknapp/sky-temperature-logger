#include "bme280.h"
#include "screen_types.h"

#include <Arduino.h>

static Bme280 g_bme;
static uint32_t g_next_ms = 0;

static void print_centi(int32_t centi) {
  if (centi < 0) {
    Serial.print('-');
    centi = -centi;
  }
  Serial.print(centi / 100);
  Serial.print('.');
  const int32_t frac = centi % 100;
  if (frac < 10) Serial.print('0');
  Serial.print(frac);
}

static void print_banner() {
  Serial.println("screen-logger phase 1");
  Serial.println("USB sensor test. Do not connect the battery.");
  Serial.println("3.3 V BME280: VCC->3V3  GND->GND  SDA->D4  SCL->D5");
  Serial.println("Leave CSB open. Leave SDO open for address 0x76.");
  Serial.println("Do not use the 5V pin. Chip id 0x60 is a BME280; 0x58 is a BMP280.");
}

static void sample() {
  BmeReading reading;
  const BmeStatus status = g_bme.measure(&reading, kScreenSettlingDefaultMs);
  if (status != kBmeOk) {
    Serial.print("sensor error ");
    Serial.print(bme_status_text(status));
    if (g_bme.chip_id() == kBmpChipId) Serial.print(" chip is BMP280, no humidity");
    Serial.print(" id=0x");
    Serial.println(g_bme.chip_id(), HEX);
    digitalWrite(LED_RED, LOW);
    delay(30);
    digitalWrite(LED_RED, HIGH);
    return;
  }
  Serial.print("temp_C=");
  if (!reading.temp_stored) Serial.print("unrepresentable");
  else {
    print_centi(reading.temp_centi);
    if (reading.temp_outside) Serial.print(" outside-spec");
  }
  Serial.print(" humidity_pct=");
  if (!reading.humidity_stored) Serial.print("unrepresentable");
  else print_centi(reading.humidity_centi);
  Serial.print(" pressure_hPa=");
  if (!reading.pressure_stored) Serial.print("unrepresentable");
  else {
    print_centi(static_cast<int32_t>(reading.pressure_pa));
    if (reading.pressure_outside) Serial.print(" outside-spec");
  }
  Serial.print(" raw_t=");
  Serial.print(g_bme.raw_temperature());
  Serial.print(" raw_p=");
  Serial.print(g_bme.raw_pressure());
  Serial.print(" raw_h=");
  Serial.println(g_bme.raw_humidity());
  digitalWrite(LED_BLUE, LOW);
  delay(20);
  digitalWrite(LED_BLUE, HIGH);
}

void setup() {
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  digitalWrite(LED_RED, HIGH);
  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_BLUE, HIGH);

  Serial.begin(115200);
  const uint32_t wait_until = millis() + 3000;
  while (!Serial && (int32_t)(millis() - wait_until) < 0) delay(10);
  print_banner();
  delay(50);
  if (!g_bme.begin()) {
    Serial.print("BME280 not detected: ");
    Serial.print(bme_status_text(g_bme.last_status()));
    Serial.print(" id=0x");
    Serial.println(g_bme.chip_id(), HEX);
  } else {
    Serial.print("BME280 at 0x");
    Serial.println(g_bme.address(), HEX);
    sample();
  }
  g_next_ms = millis() + 5000;
}

void loop() {
  if ((int32_t)(millis() - g_next_ms) < 0) return;
  g_next_ms = millis() + 5000;
  if (g_bme.last_status() == kBmeNoDevice || g_bme.last_status() == kBmeBadId) {
    if (!g_bme.begin()) {
      Serial.println("sensor error no-ack. Check 3V3, GND, SDA, SCL.");
      return;
    }
  }
  sample();
}
