#include "battery.h"

#include "sky_types.h"

#include <Arduino.h>

/* XIAO nRF52840 Sense Arduino pin 23 is P0.17, the BQ25101 ~CHG pin.
 * Open drain, low while the charger is actually charging. */
static const uint8_t kChargeStatusPin = 23;

void battery_begin() {
  analogReadResolution(12);
  analogReference(AR_DEFAULT);
  pinMode(VBAT_ENABLE, OUTPUT);
  digitalWrite(VBAT_ENABLE, LOW);
  pinMode(kChargeStatusPin, INPUT_PULLUP);
}

bool battery_charging() { return digitalRead(kChargeStatusPin) == LOW; }

/* Divider math, raw × 3.6 V × 1510/510, read 4.009 V on a fully charged
 * cell (4.20 V). One point, so the correction is a scale. */
static const uint32_t kMeterMv = 4200;
static const uint32_t kUnscaledMv = 4009;

uint16_t battery_read_mv() {
  digitalWrite(VBAT_ENABLE, LOW);
  delay(10);
  (void)analogRead(PIN_VBAT);
  const uint32_t raw = analogRead(PIN_VBAT);
  uint32_t mv =
      static_cast<uint32_t>((static_cast<uint64_t>(raw) * 3600ull * 1510ull) / (4096ull * 510ull));
  mv = static_cast<uint32_t>((static_cast<uint64_t>(mv) * kMeterMv) / kUnscaledMv);
  if (mv > 65535u) return 65535u;
  return static_cast<uint16_t>(mv);
}

bool battery_present(uint16_t mv) { return mv >= kNoBatteryMv; }
bool battery_critical(uint16_t mv) { return battery_present(mv) && mv < kCriticalBatteryMv; }
bool battery_warn(uint16_t mv) { return battery_present(mv) && mv < kWarnBatteryMv; }
