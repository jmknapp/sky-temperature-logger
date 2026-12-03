#include "codec.h"
#include "mock_flash.h"
#include "ring_log.h"

#include <stdio.h>
#include <string.h>

static int g_fails = 0;

#define EXPECT(cond)                                                                 \
  do {                                                                               \
    if (!(cond)) {                                                                   \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                         \
      g_fails++;                                                                     \
    }                                                                                \
  } while (0)

static LogGeometry test_geo() {
  LogGeometry g;
  g.sector_size = 256;
  g.log_base = 512;
  g.log_bytes = 1024;
  return g;
}

static SkyRecord make_rec(int16_t sky, int16_t amb, uint16_t mv, uint16_t flags) {
  SkyRecord r;
  memset(&r, 0, sizeof(r));
  r.sky_temp_centiC = sky;
  r.ambient_temp_centiC = amb;
  r.battery_mV = mv;
  r.flags = flags;
  r.timestamp = 1700000000u;
  return r;
}

static bool contains(RingLog& log, uint32_t seq) {
  SkyRecord rec;
  ReadBatch batch;
  if (!log.read_from(seq, 1, &rec, &batch)) return false;
  return batch.count == 1 && rec.sequence == seq;
}

static void test_pec_and_temperature() {
  const uint8_t sleep_bytes[] = {0xB4, 0xFF};
  EXPECT(crc8_smbus(sleep_bytes, 2) == 0xE8);
  const uint8_t read_bytes[] = {0xB4, 0x07, 0xB5, 0xD2, 0x3A};
  EXPECT(crc8_smbus(read_bytes, 5) == 0x30);

  TempRead room = interpret_mlx_raw(0x3AD2, kTempObject);
  EXPECT(room.stored);
  EXPECT(!room.outside_spec);
  EXPECT(room.centi_c == 2801);

  TempRead cold = interpret_mlx_raw(0x27AD, kTempObject);
  EXPECT(cold.stored);
  EXPECT(!cold.outside_spec);
  EXPECT(cold.centi_c == -7001);

  TempRead too_hot = interpret_mlx_raw(0x7FFF, kTempObject);
  EXPECT(!too_hot.stored);
  EXPECT(too_hot.centi_c == 0);
}

static void test_record_bytes() {
  SkyRecord rec = make_rec(0x1234, static_cast<int16_t>(0xABCD), 0x0FA0, 0x0001);
  rec.sequence = 0x01020304u;
  rec.timestamp = 0x05060708u;
  uint8_t raw[16];
  pack_record(rec, raw);
  const uint8_t expect[] = {0x04, 0x03, 0x02, 0x01, 0x08, 0x07, 0x06, 0x05,
                            0x34, 0x12, 0xCD, 0xAB, 0xA0, 0x0F, 0x01, 0x00};
  EXPECT(memcmp(raw, expect, 16) == 0);
  SkyRecord back;
  EXPECT(unpack_record(raw, &back));
  EXPECT(back.sequence == rec.sequence);
  EXPECT(back.sky_temp_centiC == rec.sky_temp_centiC);
  EXPECT(back.flags == 1);

  StatusPacket st;
  memset(&st, 0, sizeof(st));
  st.protocol_version = kProtocolVersion;
  st.battery_mV = 4012;
  st.device_id_lo = 0x11223344u;
  st.record_count = 3;
  st.sample_unix = 1700000000u;
  st.reserved = kStatusMarkSampleTime;
  st.die_centi = 2525;
  st.tail_pad = 1;
  st.part = 0x00052840u;
  uint8_t packed[kStatusBytes];
  pack_status(st, packed);
  EXPECT(kStatusBytes == 60);
  StatusPacket out;
  EXPECT(unpack_status(packed, &out));
  EXPECT(out.battery_mV == 4012);
  EXPECT(out.device_id_lo == 0x11223344u);
  EXPECT(out.record_count == 3);
  EXPECT(out.sample_unix == 1700000000u);
  EXPECT(out.reserved == kStatusMarkSampleTime);
  EXPECT(out.die_centi == 2525);
  EXPECT(out.tail_pad == 1);
  EXPECT(out.part == 0x00052840u);
  EXPECT(adv_interval_units(250) == 400);
}

static void test_append_and_reboot() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.boot_count() == 1);
  EXPECT(log.count() == 0);
  EXPECT(log.capacity() == 28);
  EXPECT(log.append(make_rec(1000, 2000, 4000, kFlagTimeValid)));
  EXPECT(log.append(make_rec(1100, 2000, 3990, kFlagTimeValid)));
  EXPECT(log.append(make_rec(1200, 2000, 3980, kFlagTimeValid)));
  EXPECT(log.count() == 3);
  EXPECT(log.oldest() == 1);
  EXPECT(log.newest() == 3);
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.boot_count() == 2);
  EXPECT(log.count() == 3);
  EXPECT(contains(log, 1));
  EXPECT(contains(log, 3));
  SkyRecord buf[4];
  ReadBatch batch;
  EXPECT(log.read_from(1, 3, buf, &batch));
  EXPECT(batch.count == 3);
  EXPECT(buf[0].sky_temp_centiC == 1000);
  EXPECT(buf[2].battery_mV == 3980);
  EXPECT(buf[2].sequence == 3);
  EXPECT(log.append_event(kFlagReboot, 0, false));
  EXPECT(log.newest() == 4);
  EXPECT(log.read_from(4, 1, buf, &batch));
  EXPECT(batch.count == 1);
  EXPECT((buf[0].flags & kFlagReboot) != 0);
  EXPECT((buf[0].flags & kFlagTimeValid) == 0);
  EXPECT((buf[0].flags & kFlagSkyInvalid) != 0);
}

static void test_wrap() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  for (int i = 0; i < 29; ++i) {
    EXPECT(log.append(make_rec(static_cast<int16_t>(i), 2000, 3800, kFlagTimeValid)));
  }
  EXPECT(log.newest() == 29);
  EXPECT(log.oldest() == 8);
  EXPECT(log.count() == 22);
  EXPECT(!contains(log, 1));
  EXPECT(!contains(log, 7));
  EXPECT(contains(log, 8));
  EXPECT(contains(log, 29));
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.oldest() == 8);
  EXPECT(log.newest() == 29);
  EXPECT(contains(log, 8));
  EXPECT(!contains(log, 1));
}

static void test_torn_write() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.append(make_rec(100, 200, 3700, kFlagTimeValid)));
  flash.arm_tear(4);
  EXPECT(!log.append(make_rec(101, 200, 3700, kFlagTimeValid)));
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(contains(log, 1));
  EXPECT(!contains(log, 2));
  EXPECT(log.append(make_rec(202, 200, 3700, kFlagTimeValid)));
  EXPECT(contains(log, 2));
  EXPECT(log.newest() == 2);
  SkyRecord buf[1];
  ReadBatch batch;
  EXPECT(log.read_from(2, 1, buf, &batch));
  EXPECT(buf[0].sky_temp_centiC == 202);
}

static void test_corrupt_record() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.append(make_rec(1, 2, 3600, kFlagTimeValid)));
  EXPECT(log.append(make_rec(3, 2, 3600, kFlagTimeValid)));
  EXPECT(log.append(make_rec(5, 2, 3600, kFlagTimeValid)));
  flash.bytes()[576 + 12] ^= 0xFF;
  SkyRecord buf[3];
  ReadBatch batch;
  EXPECT(log.read_from(1, 3, buf, &batch));
  EXPECT(batch.count == 1);
  EXPECT(buf[0].sequence == 1);
  EXPECT(!batch.gap);
  EXPECT(batch.next_sequence == 2);
  EXPECT(log.read_from(batch.next_sequence, 3, buf, &batch));
  EXPECT(batch.gap);
  EXPECT(batch.gap_first == 2);
  EXPECT(batch.gap_last == 2);
  EXPECT(batch.next_sequence == 3);
  EXPECT(log.read_from(3, 3, buf, &batch));
  EXPECT(batch.count == 1);
  EXPECT(buf[0].sequence == 3);
  EXPECT(buf[0].sky_temp_centiC == 5);
}

static void test_config_persists() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  LoggerConfig cfg = log.config();
  EXPECT(log.config().radio_wakeup_min == kDefaultRadioWakeupMin);
  cfg.sampling_interval_s = 600;
  cfg.adv_duration_s = 15;
  cfg.radio_wakeup_min = 15;
  memcpy(cfg.name, "Yard", 5);
  EXPECT(log.set_config(cfg));
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.config().sampling_interval_s == 600);
  EXPECT(log.config().adv_duration_s == 15);
  EXPECT(log.config().radio_wakeup_min == 15);
  EXPECT(strcmp(log.config().name, "Yard") == 0);
  EXPECT(log.boot_count() == 2);
  LoggerConfig tiny = log.config();
  tiny.sampling_interval_s = 1;
  tiny.settling_ms = 1;
  tiny.radio_wakeup_min = 0;
  EXPECT(log.set_config(tiny));
  EXPECT(log.config().sampling_interval_s == kIntervalMinS);
  EXPECT(log.config().settling_ms == kSettlingMinMs);
  EXPECT(log.config().radio_wakeup_min == kDefaultRadioWakeupMin);
  tiny.radio_wakeup_min = 1;
  EXPECT(log.set_config(tiny));
  EXPECT(log.config().radio_wakeup_min == kRadioWakeupMinMin);
  tiny.radio_wakeup_min = 9999;
  EXPECT(log.set_config(tiny));
  EXPECT(log.config().radio_wakeup_min == kRadioWakeupMaxMin);
}

static void test_clock_sync_record() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.append_event(kFlagReboot, 4, false));
  SkyRecord buf[1];
  ReadBatch batch;
  EXPECT(log.read_from(1, 1, buf, &batch));
  EXPECT(buf[0].timestamp == 4);
  EXPECT((buf[0].flags & kFlagTimeValid) == 0);
  EXPECT(log.append_clock_sync(1700000900u, 900u, 9, true));
  EXPECT(log.read_from(2, 1, buf, &batch));
  EXPECT(buf[0].timestamp == 1700000900u);
  EXPECT(static_cast<uint16_t>(buf[0].sky_temp_centiC) == 900);
  EXPECT(buf[0].ambient_temp_centiC == 0);
  EXPECT(buf[0].battery_mV == 9);
  EXPECT((buf[0].flags & (kFlagClockSync | kFlagTimeValid | kFlagSkyInvalid)) ==
         (kFlagClockSync | kFlagTimeValid | kFlagSkyInvalid));
  EXPECT(log.append_clock_sync(1700000000u, 0x0001012Cu, 0, false));
  EXPECT(log.read_from(3, 1, buf, &batch));
  EXPECT(static_cast<uint16_t>(buf[0].sky_temp_centiC) == 0x012C);
  EXPECT(static_cast<uint16_t>(buf[0].ambient_temp_centiC) == 1);
  EXPECT(buf[0].battery_mV == 0);
}

static void test_adaptive_interval() {
  EXPECT(adaptive_sample_interval(300, 300, 0, false, false) == 300);
  EXPECT(adaptive_sample_interval(300, 300, 2600, true, true) == kCriticalIntervalS);
  EXPECT(adaptive_sample_interval(300, 300, 0, true, false) == 300);
  EXPECT(adaptive_sample_interval(300, 5, 0, true, false) == 7);
  EXPECT(adaptive_sample_interval(300, 160, 0, true, false) == 240);
  EXPECT(adaptive_sample_interval(300, 300, 2600, true, false) == 17);
  EXPECT(adaptive_sample_interval(300, 60, 2600, true, false) == kAdaptiveMinS);
  EXPECT(adaptive_sample_interval(300, 5, 10, true, false) == 7);
  EXPECT(adaptive_sample_interval(300, 5, 150, true, false) == 5);
  EXPECT(adaptive_sample_interval(60, 40, 0, true, false) == 60);
  EXPECT(adaptive_sample_interval(30, 30, 2000, true, false) == kAdaptiveMinS);
  EXPECT(adaptive_rate_is_rough(300, 2000));
  EXPECT(adaptive_rate_is_rough(300, 750));
  EXPECT(!adaptive_rate_is_rough(300, 737));
  EXPECT(!adaptive_rate_is_rough(300, 150));
  EXPECT(!adaptive_rate_is_rough(300, 0));
  EXPECT(adaptive_sample_interval(300, 60, 0, true, false) == 90);
  EXPECT(adaptive_hold_rough(90, 100, 460, false) == 60);
  EXPECT(adaptive_hold_rough(90, 460, 460, false) == 90);
  EXPECT(adaptive_hold_rough(90, 100, 0, false) == 90);
  EXPECT(adaptive_hold_rough(7, 100, 460, false) == 7);
  EXPECT(adaptive_hold_rough(kCriticalIntervalS, 100, 460, true) == kCriticalIntervalS);
}

static void test_erase_records_keeps_config() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.append(make_rec(10, 20, 3700, 1)));
  EXPECT(log.append(make_rec(11, 21, 3700, 1)));
  LoggerConfig cfg = log.config();
  cfg.sampling_interval_s = 600;
  EXPECT(log.set_config(cfg));
  EXPECT(log.clear_records());
  EXPECT(log.count() == 0);
  EXPECT(log.oldest() == 0);
  EXPECT(log.newest() == 0);
  EXPECT(log.config().sampling_interval_s == 600);
  EXPECT(log.append(make_rec(13, 23, 3700, 1)));
  EXPECT(log.newest() == 1);
  EXPECT(log.mount(flash, test_geo()));
  EXPECT(log.count() == 1);
  EXPECT(log.newest() == 1);
  EXPECT(log.config().sampling_interval_s == 600);
  SkyRecord kept;
  ReadBatch kept_batch;
  EXPECT(log.read_from(1, 1, &kept, &kept_batch));
  EXPECT(kept.sky_temp_centiC == 13);
  EXPECT(!contains(log, 2));
}

static void test_live_packet() {
  DataRequest req;
  memset(&req, 0, sizeof(req));
  req.opcode = kOpLive;
  uint8_t raw[kRequestBytes];
  pack_request(req, raw);
  DataRequest back;
  EXPECT(unpack_request(raw, &back));
  EXPECT(back.opcode == kOpLive);
  req.opcode = kOpLiveStop;
  pack_request(req, raw);
  EXPECT(unpack_request(raw, &back));
  EXPECT(back.opcode == kOpLiveStop);
  raw[0] = 9;
  EXPECT(!unpack_request(raw, &back));

  uint8_t live[kLiveBytes];
  pack_live(-1234, 2100, 0x10, 0x01020304u, live);
  const uint8_t expect[] = {4, 0x10, 0x2E, 0xFB, 0x34, 0x08, 0x04, 0x03, 0x02, 0x01};
  EXPECT(memcmp(live, expect, sizeof(expect)) == 0);
}

static void test_gap_when_overwritten() {
  static RingLog log;
  MockFlash flash(256, 1536);
  EXPECT(log.mount(flash, test_geo()));
  for (int i = 0; i < 29; ++i) EXPECT(log.append(make_rec(1, 1, 3600, 0)));
  SkyRecord buf[4];
  ReadBatch batch;
  EXPECT(log.read_from(1, 4, buf, &batch));
  EXPECT(batch.gap);
  EXPECT(batch.gap_first == 1);
  EXPECT(batch.gap_last == 7);
  EXPECT(batch.next_sequence == 8);
  EXPECT(batch.count == 0);
}

int run_screen_tests();

int main() {
  test_pec_and_temperature();
  test_record_bytes();
  test_append_and_reboot();
  test_wrap();
  test_torn_write();
  test_corrupt_record();
  test_config_persists();
  test_adaptive_interval();
  test_erase_records_keeps_config();
  test_clock_sync_record();
  test_live_packet();
  test_gap_when_overwritten();
  g_fails += run_screen_tests();
  if (g_fails == 0) {
    printf("All host tests passed\n");
    return 0;
  }
  printf("%d assertion(s) failed\n", g_fails);
  return 1;
}
