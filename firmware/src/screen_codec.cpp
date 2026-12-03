#include "screen_codec.h"

#include "codec.h"

#include <string.h>

void screen_config_defaults(LoggerConfig* cfg) {
  memset(cfg, 0, sizeof(*cfg));
  cfg->sampling_interval_s = kScreenDefaultIntervalS;
  cfg->adv_duration_s = kDefaultAdvDurationS;
  cfg->adv_interval_ms = kDefaultAdvIntervalMs;
  cfg->settling_ms = kScreenSettlingDefaultMs;
  cfg->radio_wakeup_min = kScreenDefaultRadioWakeupMin;
  memcpy(cfg->name, "ScreenLog", 10);
}

void screen_config_clamp(LoggerConfig* cfg) {
  if (cfg->sampling_interval_s < kIntervalMinS) cfg->sampling_interval_s = kIntervalMinS;
  if (cfg->sampling_interval_s > kIntervalMaxS) cfg->sampling_interval_s = kIntervalMaxS;
  if (cfg->adv_duration_s < kAdvDurationMinS) cfg->adv_duration_s = kAdvDurationMinS;
  if (cfg->adv_duration_s > kAdvDurationMaxS) cfg->adv_duration_s = kAdvDurationMaxS;
  if (cfg->adv_interval_ms < kAdvIntervalMinMs) cfg->adv_interval_ms = kAdvIntervalMinMs;
  if (cfg->adv_interval_ms > kAdvIntervalMaxMs) cfg->adv_interval_ms = kAdvIntervalMaxMs;
  if (cfg->settling_ms < kScreenSettlingMinMs) cfg->settling_ms = kScreenSettlingMinMs;
  if (cfg->settling_ms > kScreenSettlingMaxMs) cfg->settling_ms = kScreenSettlingMaxMs;
  if (cfg->radio_wakeup_min == 0) cfg->radio_wakeup_min = kScreenDefaultRadioWakeupMin;
  if (cfg->radio_wakeup_min < kRadioWakeupMinMin) cfg->radio_wakeup_min = kRadioWakeupMinMin;
  if (cfg->radio_wakeup_min > kRadioWakeupMaxMin) cfg->radio_wakeup_min = kRadioWakeupMaxMin;
  char cleaned[16];
  memset(cleaned, 0, sizeof(cleaned));
  size_t n = 0;
  for (size_t i = 0; i < 15 && cfg->name[i] != '\0'; ++i) {
    unsigned char c = static_cast<unsigned char>(cfg->name[i]);
    if (c < 0x20 || c > 0x7E) c = '_';
    cleaned[n++] = static_cast<char>(c);
  }
  if (n == 0) memcpy(cleaned, "ScreenLog", 10);
  memcpy(cfg->name, cleaned, sizeof(cfg->name));
}

bool unpack_screen_config(const uint8_t in[32], LoggerConfig* cfg) {
  screen_config_defaults(cfg);
  cfg->sampling_interval_s = load_u16(in + 0);
  cfg->adv_duration_s = load_u16(in + 2);
  cfg->adv_interval_ms = load_u16(in + 4);
  cfg->settling_ms = load_u16(in + 6);
  memcpy(cfg->name, in + 8, 16);
  cfg->name[15] = '\0';
  cfg->radio_wakeup_min = load_u16(in + 24);
  screen_config_clamp(cfg);
  return true;
}

void pack_screen_record(const ScreenRecord& rec, uint8_t out[20]) {
  store_u32(out + 0, rec.sequence);
  store_u32(out + 4, rec.timestamp);
  store_u16(out + 8, static_cast<uint16_t>(rec.temp_centi));
  store_u16(out + 10, rec.humidity_centi);
  store_u32(out + 12, rec.pressure_pa);
  store_u16(out + 16, rec.battery_mV);
  store_u16(out + 18, rec.flags);
}

bool unpack_screen_record(const uint8_t in[20], ScreenRecord* rec) {
  rec->sequence = load_u32(in + 0);
  rec->timestamp = load_u32(in + 4);
  rec->temp_centi = static_cast<int16_t>(load_u16(in + 8));
  rec->humidity_centi = load_u16(in + 10);
  rec->pressure_pa = load_u32(in + 12);
  rec->battery_mV = load_u16(in + 16);
  rec->flags = load_u16(in + 18);
  return true;
}

void pack_screen_slot(const ScreenRecord& rec, uint8_t out[32]) {
  memset(out, 0xFF, 32);
  store_u32(out + 0, kScreenRecordMagic);
  pack_screen_record(rec, out + 4);
  store_u16(out + 24, crc16_ccitt(out + 4, kScreenRecordBytes));
  store_u16(out + 26, kCommit);
}

bool unpack_screen_slot(const uint8_t in[32], ScreenRecord* rec) {
  if (load_u32(in) != kScreenRecordMagic) return false;
  if (load_u16(in + 26) != kCommit) return false;
  if (crc16_ccitt(in + 4, kScreenRecordBytes) != load_u16(in + 24)) return false;
  return unpack_screen_record(in + 4, rec);
}

void pack_screen_header(uint32_t generation, uint32_t first_seq, uint8_t out[32]) {
  memset(out, 0xFF, 32);
  store_u32(out + 0, kScreenHeaderMagic);
  store_u32(out + 4, generation);
  store_u32(out + 8, first_seq);
  store_u16(out + 16, crc16_ccitt(out, 12));
  store_u16(out + 18, kCommit);
}

bool unpack_screen_header(const uint8_t in[32], uint32_t* generation, uint32_t* first_seq,
                          uint32_t* last_seq) {
  if (load_u32(in) != kScreenHeaderMagic) return false;
  if (load_u16(in + 18) != kCommit) return false;
  if (crc16_ccitt(in, 12) != load_u16(in + 16)) return false;
  *generation = load_u32(in + 4);
  *first_seq = load_u32(in + 8);
  *last_seq = load_u32(in + 12);
  return true;
}

void pack_screen_status(const ScreenStatus& s, uint8_t out[kScreenStatusBytes]) {
  memset(out, 0, kScreenStatusBytes);
  out[0] = s.protocol_version;
  out[1] = s.state_flags;
  store_u16(out + 2, static_cast<uint16_t>(s.temp_centi));
  store_u16(out + 4, s.humidity_centi);
  store_u32(out + 6, s.pressure_pa);
  store_u16(out + 10, s.battery_mV);
  store_u16(out + 12, s.firmware_version);
  store_u32(out + 14, s.record_count);
  store_u32(out + 18, s.oldest_sequence);
  store_u32(out + 22, s.newest_sequence);
  store_u32(out + 26, s.unix_time);
  store_u16(out + 30, s.seconds_to_next_sample);
  store_u16(out + 32, s.adv_seconds_remaining);
  store_u32(out + 34, s.error_bits);
  store_u16(out + 38, s.sampling_interval_s);
  store_u16(out + 40, s.marks);
  store_u32(out + 42, s.device_id_lo);
  store_u32(out + 46, s.device_id_hi);
  store_u16(out + 50, s.erase_state);
  store_u32(out + 52, s.sample_unix);
  store_u16(out + 56, static_cast<uint16_t>(s.die_centi));
  store_u16(out + 58, s.tail_pad);
  store_u32(out + 60, s.part);
}

bool unpack_screen_status(const uint8_t in[kScreenStatusBytes], ScreenStatus* s) {
  memset(s, 0, sizeof(*s));
  s->protocol_version = in[0];
  s->state_flags = in[1];
  s->temp_centi = static_cast<int16_t>(load_u16(in + 2));
  s->humidity_centi = load_u16(in + 4);
  s->pressure_pa = load_u32(in + 6);
  s->battery_mV = load_u16(in + 10);
  s->firmware_version = load_u16(in + 12);
  s->record_count = load_u32(in + 14);
  s->oldest_sequence = load_u32(in + 18);
  s->newest_sequence = load_u32(in + 22);
  s->unix_time = load_u32(in + 26);
  s->seconds_to_next_sample = load_u16(in + 30);
  s->adv_seconds_remaining = load_u16(in + 32);
  s->error_bits = load_u32(in + 34);
  s->sampling_interval_s = load_u16(in + 38);
  s->marks = load_u16(in + 40);
  s->device_id_lo = load_u32(in + 42);
  s->device_id_hi = load_u32(in + 46);
  s->erase_state = load_u16(in + 50);
  s->sample_unix = load_u32(in + 52);
  s->die_centi = static_cast<int16_t>(load_u16(in + 56));
  s->tail_pad = load_u16(in + 58);
  s->part = load_u32(in + 60);
  return true;
}

void pack_screen_live(int16_t temp_centi, uint16_t humidity_centi, uint32_t pressure_pa, uint16_t flags,
                      uint32_t device_ms, uint8_t out[kScreenLiveBytes]) {
  memset(out, 0, kScreenLiveBytes);
  out[0] = kBatchLive;
  store_u16(out + 2, flags);
  store_u16(out + 4, static_cast<uint16_t>(temp_centi));
  store_u16(out + 6, humidity_centi);
  store_u32(out + 8, pressure_pa);
  store_u32(out + 12, device_ms);
}
