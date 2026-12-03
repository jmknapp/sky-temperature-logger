#include "bme280.h"

#include <Arduino.h>
#include <Wire.h>
#include <string.h>

namespace {
constexpr uint8_t kRegCalib = 0x88;
constexpr uint8_t kRegId = 0xD0;
constexpr uint8_t kRegReset = 0xE0;
constexpr uint8_t kRegCalibH = 0xE1;
constexpr uint8_t kRegCtrlHum = 0xF2;
constexpr uint8_t kRegStatus = 0xF3;
constexpr uint8_t kRegCtrlMeas = 0xF4;
constexpr uint8_t kRegConfig = 0xF5;
constexpr uint8_t kRegData = 0xF7;
constexpr uint8_t kResetWord = 0xB6;
constexpr uint8_t kStatusMeasuring = 1u << 3;
constexpr uint8_t kStatusUpdating = 1u << 0;
/* osrs_t = x1, osrs_p = x16, mode in the low two bits. Humidity x1 is written
 * to ctrl_hum and takes effect on the next ctrl_meas write. Filter stays off.
 */
constexpr uint8_t kCtrlSleep = 0x34;
constexpr uint8_t kCtrlForced = 0x35;
constexpr uint16_t kMeasureFloorMs = 46;
}  // namespace

Bme280::Bme280()
    : addr_(kBmeAddrLow), chip_id_(0), last_(kBmeNoDevice), raw_t_(0), raw_p_(0), raw_h_(0), ready_(false) {
  memset(&calib_, 0, sizeof(calib_));
}

const char* bme_status_text(BmeStatus status) {
  switch (status) {
    case kBmeOk:
      return "ok";
    case kBmeNoDevice:
      return "no-ack";
    case kBmeBadId:
      return "bad-id";
    case kBmeShortRead:
      return "short-read";
    case kBmeBusy:
      return "busy";
  }
  return "error";
}

bool Bme280::write_reg(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(addr_);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool Bme280::read_regs(uint8_t reg, uint8_t* dst, uint8_t len) {
  Wire.beginTransmission(addr_);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  const int got = Wire.requestFrom(addr_, len);
  if (got != len) return false;
  for (uint8_t i = 0; i < len; ++i) dst[i] = static_cast<uint8_t>(Wire.read());
  return true;
}

bool Bme280::probe(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

bool Bme280::begin() {
  ready_ = false;
  last_ = kBmeNoDevice;
  Wire.begin();
  Wire.setClock(100000);
  delay(2);
  if (probe(kBmeAddrLow)) addr_ = kBmeAddrLow;
  else if (probe(kBmeAddrHigh)) addr_ = kBmeAddrHigh;
  else return false;

  if (!write_reg(kRegReset, kResetWord)) {
    last_ = kBmeShortRead;
    return false;
  }
  delay(3);
  const uint32_t give_up = millis() + 10;
  uint8_t status = kStatusUpdating;
  while ((status & kStatusUpdating) && (int32_t)(millis() - give_up) < 0) {
    if (!read_regs(kRegStatus, &status, 1)) {
      last_ = kBmeShortRead;
      return false;
    }
    delay(1);
  }

  uint8_t id = 0;
  if (!read_regs(kRegId, &id, 1)) {
    last_ = kBmeShortRead;
    return false;
  }
  chip_id_ = id;
  if (id != kBmeChipId) {
    last_ = kBmeBadId;
    return false;
  }

  uint8_t block88[26];
  uint8_t block_h[7];
  if (!read_regs(kRegCalib, block88, sizeof(block88)) || !read_regs(kRegCalibH, block_h, sizeof(block_h))) {
    last_ = kBmeShortRead;
    return false;
  }
  if (!bme_parse_calib(block88, block_h, &calib_)) {
    last_ = kBmeBadId;
    return false;
  }
  if (!write_reg(kRegConfig, 0x00) || !write_reg(kRegCtrlHum, 0x01) || !write_reg(kRegCtrlMeas, kCtrlSleep)) {
    last_ = kBmeShortRead;
    return false;
  }
  ready_ = true;
  last_ = kBmeOk;
  return true;
}

BmeStatus Bme280::measure(BmeReading* out, uint16_t timeout_ms) {
  memset(out, 0, sizeof(*out));
  out->temp_outside = true;
  out->pressure_outside = true;
  if (!ready_) {
    last_ = kBmeNoDevice;
    return last_;
  }
  if (timeout_ms < kMeasureFloorMs) timeout_ms = kMeasureFloorMs;
  if (!write_reg(kRegCtrlMeas, kCtrlForced)) {
    last_ = kBmeShortRead;
    return last_;
  }
  const uint32_t start = millis();
  bool saw = false;
  uint8_t status = 0;
  while ((int32_t)(millis() - start) < timeout_ms) {
    if (!read_regs(kRegStatus, &status, 1)) {
      last_ = kBmeShortRead;
      return last_;
    }
    if (status & kStatusMeasuring) saw = true;
    else if (saw || (millis() - start) >= kMeasureFloorMs) break;
    delay(2);
  }
  if (status & kStatusMeasuring) {
    last_ = kBmeBusy;
    return last_;
  }
  uint8_t raw[8];
  if (!read_regs(kRegData, raw, sizeof(raw))) {
    last_ = kBmeShortRead;
    return last_;
  }
  raw_p_ = (static_cast<int32_t>(raw[0]) << 12) | (static_cast<int32_t>(raw[1]) << 4) |
           (static_cast<int32_t>(raw[2]) >> 4);
  raw_t_ = (static_cast<int32_t>(raw[3]) << 12) | (static_cast<int32_t>(raw[4]) << 4) |
           (static_cast<int32_t>(raw[5]) >> 4);
  raw_h_ = (static_cast<int32_t>(raw[6]) << 8) | static_cast<int32_t>(raw[7]);
  bme_compensate(&calib_, raw_t_, raw_p_, raw_h_, out);
  last_ = kBmeOk;
  return kBmeOk;
}
