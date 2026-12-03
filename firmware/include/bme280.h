#pragma once

#include "bme280_math.h"

#include <stdint.h>

/* I2C BME280 on the XIAO Wire pins (D4 SDA, D5 SCL). The die is 1.71–3.6 V.
 * This driver forces one measurement and lets the chip return to sleep.
 * It does not use normal mode: a continuous run warms the die, and a
 * Stevenson screen reading is the air, not the board.
 */

constexpr uint8_t kBmeChipId = 0x60;
constexpr uint8_t kBmpChipId = 0x58;
constexpr uint8_t kBmeAddrLow = 0x76;
constexpr uint8_t kBmeAddrHigh = 0x77;

enum BmeStatus : uint8_t { kBmeOk = 0, kBmeNoDevice, kBmeBadId, kBmeShortRead, kBmeBusy };

class Bme280 {
 public:
  Bme280();
  /* Probes 0x76, then 0x77. A BMP280 (id 0x58) is reported and not used. */
  bool begin();
  /* timeout_ms is how long to wait for the conversion. The x1/x16/x1
   * measurement is about 44 ms; 100 ms is the default.
   */
  BmeStatus measure(BmeReading* out, uint16_t timeout_ms);
  uint8_t address() const { return addr_; }
  uint8_t chip_id() const { return chip_id_; }
  BmeStatus last_status() const { return last_; }
  int32_t raw_temperature() const { return raw_t_; }
  int32_t raw_pressure() const { return raw_p_; }
  int32_t raw_humidity() const { return raw_h_; }

 private:
  bool write_reg(uint8_t reg, uint8_t value);
  bool read_regs(uint8_t reg, uint8_t* dst, uint8_t len);
  bool probe(uint8_t address);

  uint8_t addr_;
  uint8_t chip_id_;
  BmeStatus last_;
  BmeCalib calib_;
  int32_t raw_t_;
  int32_t raw_p_;
  int32_t raw_h_;
  bool ready_;
};

const char* bme_status_text(BmeStatus status);
