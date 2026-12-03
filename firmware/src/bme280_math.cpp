#include "bme280_math.h"

static int16_t load_s16(const uint8_t* p) {
  return static_cast<int16_t>(static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8));
}

static uint16_t load_u16_le(const uint8_t* p) {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8));
}

bool bme_parse_calib(const uint8_t block88[26], const uint8_t block_e1[7], BmeCalib* out) {
  out->dig_T1 = load_u16_le(block88 + 0);
  out->dig_T2 = load_s16(block88 + 2);
  out->dig_T3 = load_s16(block88 + 4);
  out->dig_P1 = load_u16_le(block88 + 6);
  out->dig_P2 = load_s16(block88 + 8);
  out->dig_P3 = load_s16(block88 + 10);
  out->dig_P4 = load_s16(block88 + 12);
  out->dig_P5 = load_s16(block88 + 14);
  out->dig_P6 = load_s16(block88 + 16);
  out->dig_P7 = load_s16(block88 + 18);
  out->dig_P8 = load_s16(block88 + 20);
  out->dig_P9 = load_s16(block88 + 22);
  out->dig_H1 = block88[25];
  out->dig_H2 = load_s16(block_e1 + 0);
  out->dig_H3 = block_e1[2];
  /* 0xE4 holds humidity bits 11:4. 0xE5 holds H4 bits 3:0 and H5 bits 3:0.
   * The sign lives in bit 11, which is bit 7 of the high byte, so the high
   * byte is sign-extended before it is shifted up four places.
   */
  const int16_t h4 = static_cast<int16_t>(static_cast<int16_t>(static_cast<int8_t>(block_e1[3])) * 16);
  const int16_t h5 = static_cast<int16_t>(static_cast<int16_t>(static_cast<int8_t>(block_e1[5])) * 16);
  out->dig_H4 = static_cast<int16_t>(h4 | (block_e1[4] & 0x0F));
  out->dig_H5 = static_cast<int16_t>(h5 | (block_e1[4] >> 4));
  out->dig_H6 = static_cast<int8_t>(block_e1[6]);
  return out->dig_T1 != 0 && out->dig_P1 != 0;
}

static int32_t compensate_t(const BmeCalib* c, int32_t adc_t, int32_t* t_fine) {
  const int32_t var1 = ((((adc_t >> 3) - (static_cast<int32_t>(c->dig_T1) << 1))) *
                        static_cast<int32_t>(c->dig_T2)) >>
                       11;
  const int32_t diff = (adc_t >> 4) - static_cast<int32_t>(c->dig_T1);
  const int32_t var2 = ((((diff * diff) >> 12) * static_cast<int32_t>(c->dig_T3)) >> 14);
  *t_fine = var1 + var2;
  return (*t_fine * 5 + 128) >> 8;
}

static uint32_t compensate_p(const BmeCalib* c, int32_t adc_p, int32_t t_fine) {
  int64_t var1 = static_cast<int64_t>(t_fine) - 128000;
  int64_t var2 = var1 * var1 * static_cast<int64_t>(c->dig_P6);
  var2 = var2 + ((var1 * static_cast<int64_t>(c->dig_P5)) << 17);
  var2 = var2 + (static_cast<int64_t>(c->dig_P4) << 35);
  var1 = ((var1 * var1 * static_cast<int64_t>(c->dig_P3)) >> 8) +
         ((var1 * static_cast<int64_t>(c->dig_P2)) << 12);
  var1 = ((((static_cast<int64_t>(1) << 47) + var1)) * static_cast<int64_t>(c->dig_P1)) >> 33;
  if (var1 == 0) return 0;
  int64_t p = 1048576 - static_cast<int64_t>(adc_p);
  p = (((p << 31) - var2) * 3125) / var1;
  var1 = ((static_cast<int64_t>(c->dig_P9) * (p >> 13) * (p >> 13)) >> 25);
  var2 = (static_cast<int64_t>(c->dig_P8) * p) >> 19;
  p = ((p + var1 + var2) >> 8) + (static_cast<int64_t>(c->dig_P7) << 4);
  if (p < 0) return 0;
  if (p > 0xFFFFFFFFLL) return 0xFFFFFFFFu;
  return static_cast<uint32_t>(p);
}

static uint32_t compensate_h(const BmeCalib* c, int32_t adc_h, int32_t t_fine) {
  const int32_t var1 = t_fine - static_cast<int32_t>(76800);
  const int32_t var2_a = adc_h * 16384;
  const int32_t var3_a = static_cast<int32_t>(static_cast<int64_t>(c->dig_H4) * 1048576);
  const int32_t var4_a = static_cast<int32_t>(c->dig_H5) * var1;
  const int32_t var5_a = (((var2_a - var3_a) - var4_a) + static_cast<int32_t>(16384)) / 32768;
  const int32_t step2 = (var1 * static_cast<int32_t>(c->dig_H6)) / 1024;
  const int32_t step3 = (var1 * static_cast<int32_t>(c->dig_H3)) / 2048;
  /* The >> 10 sits on the product, before 2097152 is added. The product
   * does not fit in int32 for the full calibration range.
   */
  const int64_t step4 =
      (static_cast<int64_t>(step2) * (static_cast<int64_t>(step3) + 32768)) / 1024 + 2097152;
  const int64_t step5 = (step4 * c->dig_H2 + 8192) / 16384;
  const int64_t prod = static_cast<int64_t>(var5_a) * step5;
  const int64_t square = ((prod >> 15) * (prod >> 15)) >> 7;
  int64_t shaped = prod - ((square * c->dig_H1) >> 4);
  if (shaped < 0) shaped = 0;
  if (shaped > 419430400) shaped = 419430400;
  return static_cast<uint32_t>(shaped >> 12);
}

void bme_compensate(const BmeCalib* calib, int32_t adc_t, int32_t adc_p, int32_t adc_h, BmeReading* out) {
  out->temp_centi = 0;
  out->humidity_centi = 0;
  out->pressure_pa = 0;
  out->temp_stored = false;
  out->temp_outside = true;
  out->humidity_stored = false;
  out->pressure_stored = false;
  out->pressure_outside = true;

  const bool t_skip = adc_t == 0x80000;
  const bool p_skip = adc_p == 0x80000;
  const bool h_skip = adc_h == 0x8000;
  int32_t t_fine = 0;
  if (!t_skip) {
    const int32_t centi = compensate_t(calib, adc_t, &t_fine);
    if (centi >= -32768 && centi <= 32767) {
      out->temp_centi = static_cast<int16_t>(centi);
      out->temp_stored = true;
      out->temp_outside = centi < -4000 || centi > 8500;
    }
  }
  if (!p_skip && !t_skip) {
    const uint32_t q = compensate_p(calib, adc_p, t_fine);
    if (q != 0) {
      const uint32_t pa = static_cast<uint32_t>((static_cast<uint64_t>(q) + 128u) / 256u);
      out->pressure_pa = pa;
      out->pressure_stored = true;
      out->pressure_outside = pa < 30000u || pa > 110000u;
    }
  }
  if (!h_skip && !t_skip) {
    const uint32_t q = compensate_h(calib, adc_h, t_fine);
    const uint32_t centi = (static_cast<uint64_t>(q) * 100u + 512u) / 1024u;
    out->humidity_centi = centi > 10000u ? 10000u : static_cast<uint16_t>(centi);
    out->humidity_stored = true;
  }
}
