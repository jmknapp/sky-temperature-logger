#include "mlx90614.h"

#include <Arduino.h>

static Mlx90614 g_mlx;
static uint32_t g_next_ms = 0;

static void print_centi(int16_t centi) {
  int value = centi;
  if (value < 0) {
    Serial.print("-");
    value = -value;
  }
  Serial.print(value / 100);
  Serial.print(".");
  const int frac = value % 100;
  if (frac < 10) Serial.print("0");
  Serial.print(frac);
}

static void print_banner() {
  Serial.println("sky-temperature-logger phase 1");
  Serial.println("USB sensor test. Do not connect the battery.");
  Serial.println("Wiring: VIN->3V3  GND->GND  SDA->D4  SCL->D5");
  Serial.println("I2C 100 kHz, address 0x5A. Expect MLX90614ESF-DCI.");
  Serial.println("Confirm the can marking and that SDA/SCL idle near 3.3 V, not 5 V.");
}

static void sample() {
  TempRead object;
  TempRead ambient;
  const MlxStatus status = g_mlx.read_temperatures(&object, &ambient);
  if (status != kMlxOk) {
    Serial.print("sensor error ");
    Serial.print(mlx_status_text(status));
    Serial.println(". Check 3V3, GND, SDA, SCL, and pull-ups.");
    digitalWrite(LED_RED, LOW);
    delay(30);
    digitalWrite(LED_RED, HIGH);
    return;
  }
  Serial.print("object_C=");
  if (!object.stored) Serial.print("unrepresentable");
  else {
    print_centi(object.centi_c);
    if (object.outside_spec) Serial.print(" outside-spec");
  }
  Serial.print(" ambient_C=");
  if (!ambient.stored) Serial.print("unrepresentable");
  else {
    print_centi(ambient.centi_c);
    if (ambient.outside_spec) Serial.print(" outside-spec");
  }
  Serial.print(" raw_obj=0x");
  Serial.print(g_mlx.last_raw_object(), HEX);
  Serial.print(" raw_amb=0x");
  Serial.println(g_mlx.last_raw_ambient(), HEX);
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
  delay(1000);
  if (!g_mlx.begin()) {
    Serial.print("MLX90614 not detected: ");
    Serial.println(mlx_status_text(g_mlx.last_status()));
  }
  sample();
  g_next_ms = millis() + 5000;
}

void loop() {
  if ((int32_t)(millis() - g_next_ms) < 0) return;
  g_next_ms += 5000;
  sample();
}
