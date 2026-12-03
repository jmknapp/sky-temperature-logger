#include "mlx90614.h"

#include "codec.h"

#include <Arduino.h>
#include <Wire.h>

#ifndef SKY_SLEEP_SCL_LOW
#define SKY_SLEEP_SCL_LOW 0
#endif

static const uint8_t kMaxTries = 2;

Mlx90614::Mlx90614() : addr_(kMlxAddress), sleeping_(false), last_(kMlxOk) {}

bool Mlx90614::begin(uint8_t address) {
  addr_ = address;
  // A reset does not power-cycle the sensor, so it may still be in the
  // sleep entered at the end of the previous sample. The wake pulse is a
  // start followed by a stop when the sensor is already awake.
  sleeping_ = true;
  wake();
  uint16_t raw = 0;
  last_ = read_word(kMlxRamAmbient, &raw);
  return last_ == kMlxOk;
}

MlxStatus Mlx90614::read_word(uint8_t command, uint16_t* raw) {
  const uint8_t sa_w = static_cast<uint8_t>(addr_ << 1);
  const uint8_t sa_r = static_cast<uint8_t>(sa_w | 0x01);
  for (uint8_t attempt = 0; attempt < kMaxTries; ++attempt) {
    Wire.beginTransmission(addr_);
    Wire.write(command);
    const uint8_t nack = Wire.endTransmission(false);
    if (nack != 0) {
      last_ = kMlxNoDevice;
      delay(2);
      continue;
    }
    const int got = Wire.requestFrom(addr_, static_cast<uint8_t>(3));
    if (got != 3) {
      last_ = kMlxShortRead;
      delay(2);
      continue;
    }
    const uint8_t lo = static_cast<uint8_t>(Wire.read());
    const uint8_t hi = static_cast<uint8_t>(Wire.read());
    const uint8_t pec = static_cast<uint8_t>(Wire.read());
    const uint8_t bytes[5] = {sa_w, command, sa_r, lo, hi};
    if (crc8_smbus(bytes, 5) != pec) {
      last_ = kMlxPecFail;
      delay(2);
      continue;
    }
    *raw = static_cast<uint16_t>(lo | (static_cast<uint16_t>(hi) << 8));
    last_ = kMlxOk;
    return kMlxOk;
  }
  return last_;
}

MlxStatus Mlx90614::read_temperatures(TempRead* object, TempRead* ambient) {
  if (sleeping_) wake();
  uint16_t raw_obj = 0;
  uint16_t raw_amb = 0;
  const MlxStatus obj = read_word(kMlxRamObject, &raw_obj);
  if (obj != kMlxOk) return obj;
  const MlxStatus amb = read_word(kMlxRamAmbient, &raw_amb);
  if (amb != kMlxOk) return amb;
  *object = interpret_mlx_raw(raw_obj, kTempObject);
  *ambient = interpret_mlx_raw(raw_amb, kTempAmbient);
  last_raw_object_ = raw_obj;
  last_raw_ambient_ = raw_amb;
  return kMlxOk;
}

bool Mlx90614::sleep() {
  if (sleeping_) return true;
  const uint8_t sa_w = static_cast<uint8_t>(addr_ << 1);
  const uint8_t bytes[2] = {sa_w, kMlxSleepCommand};
  const uint8_t pec = crc8_smbus(bytes, 2);
  Wire.beginTransmission(addr_);
  Wire.write(kMlxSleepCommand);
  Wire.write(pec);
  if (Wire.endTransmission() != 0) {
    last_ = kMlxNoDevice;
    return false;
  }
  Wire.end();
#if SKY_SLEEP_SCL_LOW
  pinMode(PIN_WIRE_SCL, OUTPUT);
  digitalWrite(PIN_WIRE_SCL, LOW);
  pinMode(PIN_WIRE_SDA, INPUT);
#else
  pinMode(PIN_WIRE_SDA, INPUT);
  pinMode(PIN_WIRE_SCL, INPUT);
#endif
  sleeping_ = true;
  last_ = kMlxOk;
  return true;
}

void Mlx90614::wake() {
  if (!sleeping_) return;
  pinMode(PIN_WIRE_SCL, OUTPUT);
  pinMode(PIN_WIRE_SDA, OUTPUT);
  digitalWrite(PIN_WIRE_SCL, HIGH);
  digitalWrite(PIN_WIRE_SDA, LOW);
  delay(35);
  digitalWrite(PIN_WIRE_SDA, HIGH);
  Wire.begin();
  Wire.setClock(100000);
  sleeping_ = false;
}

const char* mlx_status_text(MlxStatus status) {
  switch (status) {
    case kMlxOk:
      return "ok";
    case kMlxNoDevice:
      return "no-ack";
    case kMlxPecFail:
      return "pec";
    case kMlxShortRead:
      return "short-read";
  }
  return "unknown";
}
