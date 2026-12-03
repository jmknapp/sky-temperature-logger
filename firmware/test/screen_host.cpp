#include "bme280_math.h"
#include "mock_flash.h"
#include "screen_codec.h"
#include "screen_log.h"

#include <stdio.h>
#include <string.h>

static int g_screen_fails = 0;

#define EXPECT(cond)                                                                 \
  do {                                                                               \
    if (!(cond)) {                                                                   \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                         \
      g_screen_fails++;                                                              \
    }                                                                                \
  } while (0)

static int64_t iabs64(int64_t v) { return v < 0 ? -v : v; }

static BmeCalib sample_calib() {
  BmeCalib c;
  memset(&c, 0, sizeof(c));
  c.dig_T1 = 27504;
  c.dig_T2 = 26435;
  c.dig_T3 = -1000;
  c.dig_P1 = 36477;
  c.dig_P2 = -10685;
  c.dig_P3 = 3024;
  c.dig_P4 = 2855;
  c.dig_P5 = 140;
  c.dig_P6 = -7;
  c.dig_P7 = 15500;
  c.dig_P8 = -14600;
  c.dig_P9 = 6000;
  c.dig_H1 = 75;
  c.dig_H2 = 338;
  c.dig_H3 = 0;
  c.dig_H4 = 244;
  c.dig_H5 = 50;
  c.dig_H6 = 30;
  return c;
}

static double double_t(const BmeCalib* c, int32_t adc, int32_t* t_fine) {
  const double var1 = ((static_cast<double>(adc) / 16384.0) - (static_cast<double>(c->dig_T1) / 1024.0)) *
                      static_cast<double>(c->dig_T2);
  const double d = (static_cast<double>(adc) / 131072.0) - (static_cast<double>(c->dig_T1) / 8192.0);
  const double var2 = d * d * static_cast<double>(c->dig_T3);
  *t_fine = static_cast<int32_t>(var1 + var2);
  return (var1 + var2) / 5120.0;
}

static double double_p(const BmeCalib* c, int32_t adc, int32_t t_fine) {
  double var1 = (static_cast<double>(t_fine) / 2.0) - 64000.0;
  double var2 = var1 * var1 * static_cast<double>(c->dig_P6) / 32768.0;
  var2 = var2 + var1 * static_cast<double>(c->dig_P5) * 2.0;
  var2 = (var2 / 4.0) + (static_cast<double>(c->dig_P4) * 65536.0);
  var1 = ((static_cast<double>(c->dig_P3) * var1 * var1 / 524288.0) +
          (static_cast<double>(c->dig_P2) * var1)) /
         524288.0;
  var1 = (1.0 + var1 / 32768.0) * static_cast<double>(c->dig_P1);
  if (var1 == 0.0) return 0;
  double p = 1048576.0 - static_cast<double>(adc);
  p = (p - (var2 / 4096.0)) * 6250.0 / var1;
  var1 = static_cast<double>(c->dig_P9) * p * p / 2147483648.0;
  var2 = p * static_cast<double>(c->dig_P8) / 32768.0;
  p = p + (var1 + var2 + static_cast<double>(c->dig_P7)) / 16.0;
  return p;
}

static double double_h(const BmeCalib* c, int32_t adc, int32_t t_fine) {
  double var_h = static_cast<double>(t_fine) - 76800.0;
  var_h = (static_cast<double>(adc) -
           (static_cast<double>(c->dig_H4) * 64.0 + static_cast<double>(c->dig_H5) / 16384.0 * var_h)) *
          (static_cast<double>(c->dig_H2) / 65536.0 *
           (1.0 + static_cast<double>(c->dig_H6) / 67108864.0 * var_h *
                      (1.0 + static_cast<double>(c->dig_H3) / 67108864.0 * var_h)));
  var_h = var_h * (1.0 - static_cast<double>(c->dig_H1) * var_h / 524288.0);
  if (var_h > 100.0) var_h = 100.0;
  if (var_h < 0.0) var_h = 0.0;
  return var_h;
}

static void test_compensation() {
  const BmeCalib c = sample_calib();
  const int32_t adc_t = 519888;
  const int32_t adc_p = 415148;
  const int32_t adc_h = 27869;
  BmeReading got;
  bme_compensate(&c, adc_t, adc_p, adc_h, &got);
  int32_t t_fine = 0;
  const double temp_c = double_t(&c, adc_t, &t_fine);
  const double press_pa = double_p(&c, adc_p, t_fine);
  const double humid = double_h(&c, adc_h, t_fine);
  const int32_t temp_centi = static_cast<int32_t>(temp_c * 100.0 + (temp_c < 0 ? -0.5 : 0.5));
  const int32_t pa = static_cast<int32_t>(press_pa + (press_pa < 0 ? -0.5 : 0.5));
  const int32_t hum_centi = static_cast<int32_t>(humid * 100.0 + 0.5);
  EXPECT(got.temp_stored);
  EXPECT(got.pressure_stored);
  EXPECT(got.humidity_stored);
  EXPECT(iabs64(got.temp_centi - temp_centi) <= 5);
  EXPECT(iabs64(static_cast<int64_t>(got.pressure_pa) - pa) <= 5);
  EXPECT(iabs64(got.humidity_centi - hum_centi) <= 10);
  if (g_screen_fails) {
    printf("temp %d vs %d  Pa %u vs %d  rh %u vs %d\n", got.temp_centi, temp_centi, got.pressure_pa, pa,
           got.humidity_centi, hum_centi);
  }

  BmeReading skipped;
  bme_compensate(&c, 0x80000, 0x80000, 0x8000, &skipped);
  EXPECT(!skipped.temp_stored);
  EXPECT(!skipped.pressure_stored);
  EXPECT(!skipped.humidity_stored);
}

static void test_calib_parse() {
  uint8_t block88[26];
  uint8_t block_e1[7];
  memset(block88, 0, sizeof(block88));
  memset(block_e1, 0, sizeof(block_e1));
  block88[0] = 0x01;
  block88[6] = 0x01;
  block_e1[3] = 0xF0;
  block_e1[4] = 0x1A;
  block_e1[5] = 0x35;
  block_e1[6] = 0x1E;
  BmeCalib c;
  EXPECT(bme_parse_calib(block88, block_e1, &c));
  EXPECT(c.dig_H4 == -246);
  EXPECT(c.dig_H5 == 849);
  EXPECT(c.dig_H6 == 30);
  block88[0] = 0;
  EXPECT(!bme_parse_calib(block88, block_e1, &c));
}

static LogGeometry test_geo() {
  LogGeometry g;
  g.sector_size = 256;
  g.log_base = 512;
  g.log_bytes = 1024;
  return g;
}

static ScreenRecord make_screen(int16_t temp, uint16_t rh, uint32_t pa) {
  ScreenRecord r;
  memset(&r, 0, sizeof(r));
  r.temp_centi = temp;
  r.humidity_centi = rh;
  r.pressure_pa = pa;
  r.battery_mV = 4000;
  r.flags = kScrTimeValid;
  r.timestamp = 1700000000u;
  return r;
}

static void test_record_and_log() {
  ScreenRecord rec = make_screen(2150, 4532, 101325);
  rec.sequence = 7;
  uint8_t raw[20];
  pack_screen_record(rec, raw);
  ScreenRecord back;
  EXPECT(unpack_screen_record(raw, &back));
  EXPECT(back.temp_centi == 2150);
  EXPECT(back.humidity_centi == 4532);
  EXPECT(back.pressure_pa == 101325u);
  uint8_t slot[32];
  pack_screen_slot(rec, slot);
  EXPECT(unpack_screen_slot(slot, &back));
  EXPECT(back.sequence == 7);
  slot[8] ^= 0xFF;
  EXPECT(!unpack_screen_slot(slot, &back));

  ScreenStatus st;
  memset(&st, 0, sizeof(st));
  st.protocol_version = kScreenProtocolVersion;
  st.temp_centi = -450;
  st.humidity_centi = 6010;
  st.pressure_pa = 98012;
  st.battery_mV = 3700;
  st.device_id_lo = 0x11223344u;
  st.die_centi = 2475;
  st.tail_pad = 1;
  st.part = 0x00052840u;
  uint8_t packed[kScreenStatusBytes];
  pack_screen_status(st, packed);
  ScreenStatus out;
  EXPECT(unpack_screen_status(packed, &out));
  EXPECT(out.temp_centi == -450);
  EXPECT(out.humidity_centi == 6010);
  EXPECT(out.pressure_pa == 98012u);
  EXPECT(out.device_id_lo == 0x11223344u);
  EXPECT(out.die_centi == 2475);
  EXPECT(out.tail_pad == 1);
  EXPECT(out.part == 0x00052840u);

  MockFlash flash(256, 1536);
  ScreenLog log;
  EXPECT(log.mount(flash, test_geo()));
  uint8_t cfgraw[32];
  memset(cfgraw, 0, sizeof(cfgraw));
  cfgraw[0] = 60;
  cfgraw[6] = 100;
  cfgraw[24] = 5;
  memcpy(cfgraw + 8, "ScreenLog", 9);
  LoggerConfig parsed;
  EXPECT(unpack_screen_config(cfgraw, &parsed));
  EXPECT(parsed.sampling_interval_s == 60u);
  EXPECT(parsed.settling_ms == 100);
  EXPECT(parsed.radio_wakeup_min == 5);
  EXPECT(log.config().sampling_interval_s == kScreenDefaultIntervalS);
  EXPECT(log.config().radio_wakeup_min == kScreenDefaultRadioWakeupMin);
  EXPECT(log.append(make_screen(2000, 4000, 100000)));
  flash.arm_tear(8);
  EXPECT(!log.append(make_screen(2100, 4100, 100100)));
  ScreenLog again;
  EXPECT(again.mount(flash, test_geo()));
  EXPECT(again.newest() == 1);
  EXPECT(again.append(make_screen(2100, 4100, 100100)));
  EXPECT(again.newest() == 2);
  ScreenRecord rows[2];
  ReadBatch batch;
  EXPECT(again.read_from(1, 2, rows, &batch));
  EXPECT(batch.count == 2);
  EXPECT(rows[0].temp_centi == 2000);
  EXPECT(rows[1].pressure_pa == 100100u);
  EXPECT(again.append_clock_sync(1700000100u, 0x12345u, 3, true));
  ScreenRecord sync;
  EXPECT(again.read_from(3, 1, &sync, &batch));
  EXPECT(batch.count == 1);
  EXPECT((sync.flags & kScrClockSync) != 0);
  EXPECT((sync.flags & kScrTempInvalid) != 0);
  EXPECT(sync.temp_centi == static_cast<int16_t>(0x2345));
  EXPECT(sync.humidity_centi == 0x1);
  EXPECT(sync.battery_mV == 3);

  LoggerConfig cfg = again.config();
  memcpy(cfg.name, "Shed", 5);
  cfg.sampling_interval_s = 60;
  EXPECT(again.set_config(cfg));
  ScreenLog third;
  EXPECT(third.mount(flash, test_geo()));
  EXPECT(third.config().sampling_interval_s == 60);
  EXPECT(strcmp(third.config().name, "Shed") == 0);
}

int run_screen_tests() {
  test_compensation();
  test_calib_parse();
  test_record_and_log();
  return g_screen_fails;
}
