#pragma once

#include <stdint.h>

/* Bosch BME280 compensation, integer form from BST-BME280-DS002 section 4.2.3.
 * Temperature is 0.01 °C. Pressure is Q24.8 pascals (divide by 256).
 * Humidity is Q22.10 percent (divide by 1024). t_fine is the integer
 * temperature term the pressure and humidity formulas require.
 * No Arduino types: the host tests compile this file alone.
 */

struct BmeCalib {
  uint16_t dig_T1;
  int16_t dig_T2;
  int16_t dig_T3;
  uint16_t dig_P1;
  int16_t dig_P2;
  int16_t dig_P3;
  int16_t dig_P4;
  int16_t dig_P5;
  int16_t dig_P6;
  int16_t dig_P7;
  int16_t dig_P8;
  int16_t dig_P9;
  uint8_t dig_H1;
  int16_t dig_H2;
  uint8_t dig_H3;
  int16_t dig_H4;
  int16_t dig_H5;
  int8_t dig_H6;
};

struct BmeReading {
  int16_t temp_centi;
  uint16_t humidity_centi;
  uint32_t pressure_pa;
  bool temp_stored;
  bool temp_outside;
  bool humidity_stored;
  bool pressure_stored;
  bool pressure_outside;
};

/* block88 is the 26 bytes at 0x88. block_e1 is the 7 bytes at 0xE1.
 * Returns false when dig_T1 or dig_P1 is 0; pressure compensation would divide by zero.
 */
bool bme_parse_calib(const uint8_t block88[26], const uint8_t block_e1[7], BmeCalib* out);

/* adc_T and adc_P are the 20-bit unsigned samples. adc_H is the 16-bit sample.
 * 0x80000 and 0x8000 are the datasheet's "measurement skipped" codes.
 * Operating-range flags follow BST-BME280-DS002: temperature -40..85 °C,
 * pressure 300..1100 hPa. Humidity is clamped to 0..100 %RH by the formula.
 */
void bme_compensate(const BmeCalib* calib, int32_t adc_t, int32_t adc_p, int32_t adc_h,
                    BmeReading* out);
