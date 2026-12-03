#include "imu_wake.h"

#include <Arduino.h>

namespace {

constexpr uint8_t kAddr = 0x6A;
constexpr uint8_t kWhoAmI = 0x6A;

constexpr uint8_t kRegWho = 0x0F;
constexpr uint8_t kRegCtrl1 = 0x10;
constexpr uint8_t kRegCtrl3 = 0x12;
constexpr uint8_t kRegCtrl6 = 0x15;
constexpr uint8_t kRegWakeSrc = 0x1B;
constexpr uint8_t kRegTapCfg = 0x58;
constexpr uint8_t kRegWakeThs = 0x5B;
constexpr uint8_t kRegWakeDur = 0x5C;
constexpr uint8_t kRegMd1 = 0x5E;

/* ±2 g full scale, 1 LSB = 2 g / 64 = 31.25 mg. 8 LSB is 0.25 g. */
constexpr uint8_t kWakeThreshold = 8;

volatile bool g_latched = false;
bool g_ready = false;

// Wire1's TWIM driver waits forever when its events are cleared. The onboard
// bus is bit-banged instead, and every wait gives up so a stuck line cannot
// block the logger.

void bus_high(uint8_t pin) { pinMode(pin, INPUT_PULLUP); }

void bus_low(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}

bool wait_high(uint8_t pin) {
  bus_high(pin);
  for (int i = 0; i < 200; ++i) {
    if (digitalRead(pin)) return true;
    delayMicroseconds(5);
  }
  return false;
}

void release_bus() {
  pinMode(PIN_WIRE1_SDA, INPUT);
  pinMode(PIN_WIRE1_SCL, INPUT);
}

bool bb_start() {
  bus_high(PIN_WIRE1_SDA);
  if (!wait_high(PIN_WIRE1_SCL)) return false;
  delayMicroseconds(5);
  bus_low(PIN_WIRE1_SDA);
  delayMicroseconds(5);
  bus_low(PIN_WIRE1_SCL);
  return true;
}

void bb_stop() {
  bus_low(PIN_WIRE1_SDA);
  wait_high(PIN_WIRE1_SCL);
  delayMicroseconds(5);
  bus_high(PIN_WIRE1_SDA);
  release_bus();
}

bool bb_write(uint8_t value) {
  for (int i = 0; i < 8; ++i) {
    if (value & 0x80) bus_high(PIN_WIRE1_SDA);
    else bus_low(PIN_WIRE1_SDA);
    value = static_cast<uint8_t>(value << 1);
    delayMicroseconds(2);
    if (!wait_high(PIN_WIRE1_SCL)) return false;
    delayMicroseconds(4);
    bus_low(PIN_WIRE1_SCL);
  }
  bus_high(PIN_WIRE1_SDA);
  delayMicroseconds(2);
  if (!wait_high(PIN_WIRE1_SCL)) return false;
  const bool ack = digitalRead(PIN_WIRE1_SDA) == LOW;
  delayMicroseconds(4);
  bus_low(PIN_WIRE1_SCL);
  return ack;
}

bool bb_read_byte(uint8_t* value, bool ack) {
  uint8_t out = 0;
  bus_high(PIN_WIRE1_SDA);
  for (int i = 0; i < 8; ++i) {
    out = static_cast<uint8_t>(out << 1);
    if (!wait_high(PIN_WIRE1_SCL)) return false;
    if (digitalRead(PIN_WIRE1_SDA)) out |= 1;
    delayMicroseconds(4);
    bus_low(PIN_WIRE1_SCL);
  }
  if (ack) bus_low(PIN_WIRE1_SDA);
  else bus_high(PIN_WIRE1_SDA);
  delayMicroseconds(2);
  if (!wait_high(PIN_WIRE1_SCL)) return false;
  delayMicroseconds(4);
  bus_low(PIN_WIRE1_SCL);
  *value = out;
  return true;
}

bool write_reg(uint8_t reg, uint8_t value) {
  const bool ok = bb_start() && bb_write(static_cast<uint8_t>(kAddr << 1)) &&
                  bb_write(reg) && bb_write(value);
  bb_stop();
  return ok;
}

bool read_reg(uint8_t reg, uint8_t* value) {
  const bool ok = bb_start() && bb_write(static_cast<uint8_t>(kAddr << 1)) && bb_write(reg) &&
                  bb_start() && bb_write(static_cast<uint8_t>((kAddr << 1) | 1)) &&
                  bb_read_byte(value, false);
  bb_stop();
  return ok;
}

void on_int1() { g_latched = true; }

}  // namespace

bool imu_wake_begin() {
  g_ready = false;
  g_latched = false;

  pinMode(PIN_WIRE1_SDA, INPUT);
  pinMode(PIN_WIRE1_SCL, INPUT);
  digitalWrite(PIN_LSM6DS3TR_C_POWER, HIGH);
  pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT_S0H1);
  delay(20);

  uint8_t who = 0;
  if (!read_reg(kRegWho, &who) || who != kWhoAmI) {
    digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);
    return false;
  }

  if (!write_reg(kRegCtrl3, 0x01)) {
    digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);
    return false;
  }
  uint8_t ctrl3 = 0x01;
  for (uint8_t i = 0; i < 50 && (ctrl3 & 0x01); ++i) {
    delay(1);
    if (!read_reg(kRegCtrl3, &ctrl3)) break;
  }

  /* 12.5 Hz, ±2 g, high-performance disabled. Wake-up is latched on INT1. */
  const bool programmed = write_reg(kRegCtrl3, 0x44) && write_reg(kRegCtrl6, 0x10) &&
                          write_reg(kRegCtrl1, 0x10) && write_reg(kRegWakeDur, 0x00) &&
                          write_reg(kRegWakeThs, kWakeThreshold) && write_reg(kRegTapCfg, 0x81) &&
                          write_reg(kRegMd1, 0x20);
  if (!programmed) {
    digitalWrite(PIN_LSM6DS3TR_C_POWER, LOW);
    return false;
  }

  uint8_t ignored = 0;
  read_reg(kRegWakeSrc, &ignored);

  pinMode(PIN_LSM6DS3TR_C_INT1, INPUT);
  attachInterrupt(digitalPinToInterrupt(PIN_LSM6DS3TR_C_INT1), on_int1, RISING);
  g_ready = true;
  return true;
}

bool imu_wake_take() {
  if (!g_ready || !g_latched) return false;
  g_latched = false;
  uint8_t ignored = 0;
  read_reg(kRegWakeSrc, &ignored);
  return true;
}
