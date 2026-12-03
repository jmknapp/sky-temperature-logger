#include "codec.h"

#include <string.h>

uint8_t crc8_smbus(const uint8_t* data, size_t len) {
  uint8_t crc = 0;
  for (size_t i = 0; i < len; ++i) {
    crc = static_cast<uint8_t>(crc ^ data[i]);
    for (int bit = 0; bit < 8; ++bit) {
      if (crc & 0x80) {
        crc = static_cast<uint8_t>((crc << 1) ^ 0x07);
      } else {
        crc = static_cast<uint8_t>(crc << 1);
      }
    }
  }
  return crc;
}

uint16_t crc16_ccitt(const uint8_t* data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; ++i) {
    crc = static_cast<uint16_t>(crc ^ (static_cast<uint16_t>(data[i]) << 8));
    for (int bit = 0; bit < 8; ++bit) {
      if (crc & 0x8000) {
        crc = static_cast<uint16_t>((crc << 1) ^ 0x1021);
      } else {
        crc = static_cast<uint16_t>(crc << 1);
      }
    }
  }
  return crc;
}

void store_u16(uint8_t* p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}

void store_u32(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
  p[2] = static_cast<uint8_t>(v >> 16);
  p[3] = static_cast<uint8_t>(v >> 24);
}

uint16_t load_u16(const uint8_t* p) {
  return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t load_u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void config_defaults(LoggerConfig* cfg) {
  memset(cfg, 0, sizeof(*cfg));
  cfg->sampling_interval_s = kDefaultIntervalS;
  cfg->adv_duration_s = kDefaultAdvDurationS;
  cfg->adv_interval_ms = kDefaultAdvIntervalMs;
  cfg->settling_ms = kDefaultSettlingMs;
  cfg->radio_wakeup_min = kDefaultRadioWakeupMin;
  memcpy(cfg->name, "SkyLogger", 10);
}

static uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

static uint16_t clamp_u16(uint16_t v, uint16_t lo, uint16_t hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

void config_clamp(LoggerConfig* cfg) {
  cfg->sampling_interval_s = clamp_u32(cfg->sampling_interval_s, kIntervalMinS, kIntervalMaxS);
  cfg->adv_duration_s = clamp_u16(cfg->adv_duration_s, kAdvDurationMinS, kAdvDurationMaxS);
  cfg->adv_interval_ms = clamp_u16(cfg->adv_interval_ms, kAdvIntervalMinMs, kAdvIntervalMaxMs);
  cfg->settling_ms = clamp_u16(cfg->settling_ms, kSettlingMinMs, kSettlingMaxMs);
  /* A zero is an old config that did not store this field. */
  if (cfg->radio_wakeup_min == 0) cfg->radio_wakeup_min = kDefaultRadioWakeupMin;
  cfg->radio_wakeup_min = clamp_u16(cfg->radio_wakeup_min, kRadioWakeupMinMin, kRadioWakeupMaxMin);
  char cleaned[16];
  memset(cleaned, 0, sizeof(cleaned));
  size_t n = 0;
  for (size_t i = 0; i < 15 && cfg->name[i] != '\0'; ++i) {
    unsigned char c = static_cast<unsigned char>(cfg->name[i]);
    if (c < 0x20 || c > 0x7E) c = '_';
    cleaned[n++] = static_cast<char>(c);
  }
  if (n == 0) {
    memcpy(cleaned, "SkyLogger", 10);
  }
  memcpy(cfg->name, cleaned, sizeof(cfg->name));
}

LogGeometry production_geometry() {
  LogGeometry g;
  g.sector_size = 4096;
  g.log_base = 8192;
  g.log_bytes = 0x180000;
  return g;
}

TempRead interpret_mlx_raw(uint16_t raw, TempKind kind) {
  TempRead out;
  out.centi_c = 0;
  out.stored = false;
  out.outside_spec = true;
  const int32_t centi = static_cast<int32_t>(raw) * 2 - 27315;
  if (centi < -32768 || centi > 32767) return out;
  out.centi_c = static_cast<int16_t>(centi);
  out.stored = true;
  if (kind == kTempObject) {
    out.outside_spec = centi < -7001 || centi > 38000;
  } else {
    out.outside_spec = centi < -4000 || centi > 8500;
  }
  return out;
}

void pack_record(const SkyRecord& rec, uint8_t out[16]) {
  store_u32(out + 0, rec.sequence);
  store_u32(out + 4, rec.timestamp);
  store_u16(out + 8, static_cast<uint16_t>(rec.sky_temp_centiC));
  store_u16(out + 10, static_cast<uint16_t>(rec.ambient_temp_centiC));
  store_u16(out + 12, rec.battery_mV);
  store_u16(out + 14, rec.flags);
}

bool unpack_record(const uint8_t in[16], SkyRecord* rec) {
  rec->sequence = load_u32(in + 0);
  rec->timestamp = load_u32(in + 4);
  rec->sky_temp_centiC = static_cast<int16_t>(load_u16(in + 8));
  rec->ambient_temp_centiC = static_cast<int16_t>(load_u16(in + 10));
  rec->battery_mV = load_u16(in + 12);
  rec->flags = load_u16(in + 14);
  return true;
}

void pack_record_slot(const SkyRecord& rec, uint8_t out[32]) {
  memset(out, 0xFF, 32);
  store_u32(out + 0, kRecordMagic);
  pack_record(rec, out + 4);
  store_u16(out + 20, crc16_ccitt(out + 4, 16));
  store_u16(out + 22, kCommit);
}

bool unpack_record_slot(const uint8_t in[32], SkyRecord* rec) {
  if (load_u32(in) != kRecordMagic) return false;
  if (load_u16(in + 22) != kCommit) return false;
  if (crc16_ccitt(in + 4, 16) != load_u16(in + 20)) return false;
  return unpack_record(in + 4, rec);
}

bool slot_bytes_empty(const uint8_t in[32]) {
  for (int i = 0; i < 32; ++i) {
    if (in[i] != 0xFF) return false;
  }
  return true;
}

void pack_sector_header(uint32_t generation, uint32_t first_seq, uint8_t out[32]) {
  memset(out, 0xFF, 32);
  store_u32(out + 0, kHeaderMagic);
  store_u32(out + 4, generation);
  store_u32(out + 8, first_seq);
  store_u16(out + 16, crc16_ccitt(out, 12));
  store_u16(out + 18, kCommit);
}

bool unpack_sector_header(const uint8_t in[32], uint32_t* generation, uint32_t* first_seq,
                          uint32_t* last_seq) {
  if (load_u32(in) != kHeaderMagic) return false;
  if (load_u16(in + 18) != kCommit) return false;
  if (crc16_ccitt(in, 12) != load_u16(in + 16)) return false;
  *generation = load_u32(in + 4);
  *first_seq = load_u32(in + 8);
  *last_seq = load_u32(in + 12);
  return true;
}

void pack_status(const StatusPacket& s, uint8_t out[kStatusBytes]) {
  memset(out, 0, kStatusBytes);
  out[0] = s.protocol_version;
  out[1] = s.state_flags;
  store_u16(out + 2, static_cast<uint16_t>(s.sky_centi_c));
  store_u16(out + 4, static_cast<uint16_t>(s.ambient_centi_c));
  store_u16(out + 6, s.battery_mV);
  store_u16(out + 8, s.firmware_version);
  store_u32(out + 10, s.record_count);
  store_u32(out + 14, s.oldest_sequence);
  store_u32(out + 18, s.newest_sequence);
  store_u32(out + 22, s.unix_time);
  store_u16(out + 26, s.seconds_to_next_sample);
  store_u16(out + 28, s.adv_seconds_remaining);
  store_u32(out + 30, s.error_bits);
  store_u16(out + 34, s.sampling_interval_s);
  store_u16(out + 36, s.reserved);
  store_u32(out + 38, s.device_id_lo);
  store_u32(out + 42, s.device_id_hi);
  store_u16(out + 46, s.pad);
  store_u32(out + 48, s.sample_unix);
  store_u16(out + 52, static_cast<uint16_t>(s.die_centi));
  store_u16(out + 54, s.tail_pad);
  store_u32(out + 56, s.part);
}

bool unpack_status(const uint8_t in[kStatusBytes], StatusPacket* s) {
  memset(s, 0, sizeof(*s));
  s->protocol_version = in[0];
  s->state_flags = in[1];
  s->sky_centi_c = static_cast<int16_t>(load_u16(in + 2));
  s->ambient_centi_c = static_cast<int16_t>(load_u16(in + 4));
  s->battery_mV = load_u16(in + 6);
  s->firmware_version = load_u16(in + 8);
  s->record_count = load_u32(in + 10);
  s->oldest_sequence = load_u32(in + 14);
  s->newest_sequence = load_u32(in + 18);
  s->unix_time = load_u32(in + 22);
  s->seconds_to_next_sample = load_u16(in + 26);
  s->adv_seconds_remaining = load_u16(in + 28);
  s->error_bits = load_u32(in + 30);
  s->sampling_interval_s = load_u16(in + 34);
  s->reserved = load_u16(in + 36);
  s->device_id_lo = load_u32(in + 38);
  s->device_id_hi = load_u32(in + 42);
  s->pad = load_u16(in + 46);
  s->sample_unix = load_u32(in + 48);
  s->die_centi = static_cast<int16_t>(load_u16(in + 52));
  s->tail_pad = load_u16(in + 54);
  s->part = load_u32(in + 56);
  return s->protocol_version == kProtocolVersion;
}

void pack_config(const LoggerConfig& cfg, uint8_t out[kConfigBytes]) {
  memset(out, 0, kConfigBytes);
  store_u16(out + 0, static_cast<uint16_t>(cfg.sampling_interval_s));
  store_u16(out + 2, cfg.adv_duration_s);
  store_u16(out + 4, cfg.adv_interval_ms);
  store_u16(out + 6, cfg.settling_ms);
  memcpy(out + 8, cfg.name, 16);
  store_u16(out + 24, cfg.radio_wakeup_min);
}

bool unpack_config(const uint8_t in[kConfigBytes], LoggerConfig* cfg) {
  config_defaults(cfg);
  cfg->sampling_interval_s = load_u16(in + 0);
  cfg->adv_duration_s = load_u16(in + 2);
  cfg->adv_interval_ms = load_u16(in + 4);
  cfg->settling_ms = load_u16(in + 6);
  memcpy(cfg->name, in + 8, 16);
  cfg->name[15] = '\0';
  cfg->radio_wakeup_min = load_u16(in + 24);
  config_clamp(cfg);
  return true;
}

void pack_request(const DataRequest& r, uint8_t out[kRequestBytes]) {
  out[0] = r.opcode;
  out[1] = 0;
  store_u16(out + 2, r.max_records);
  store_u32(out + 4, r.sequence);
}

bool unpack_request(const uint8_t in[kRequestBytes], DataRequest* r) {
  r->opcode = in[0];
  r->max_records = load_u16(in + 2);
  r->sequence = load_u32(in + 4);
  return r->opcode == kOpStart || r->opcode == kOpAck || r->opcode == kOpAbort || r->opcode == kOpErase ||
         r->opcode == kOpLive || r->opcode == kOpLiveStop;
}

void pack_live(int16_t sky_centi, int16_t ambient_centi, uint8_t flags, uint32_t device_ms,
               uint8_t out[kLiveBytes]) {
  out[0] = kBatchLive;
  out[1] = flags;
  store_u16(out + 2, static_cast<uint16_t>(sky_centi));
  store_u16(out + 4, static_cast<uint16_t>(ambient_centi));
  store_u32(out + 6, device_ms);
}

void pack_clock(const ClockCommand& c, uint8_t out[kClockBytes]) {
  store_u32(out + 0, c.unix_utc);
  store_u16(out + 4, c.metadata_version);
  store_u16(out + 6, c.reserved);
}

bool unpack_clock(const uint8_t in[kClockBytes], ClockCommand* c) {
  c->unix_utc = load_u32(in + 0);
  c->metadata_version = load_u16(in + 4);
  c->reserved = load_u16(in + 6);
  return c->unix_utc >= 1700000000u;
}

uint16_t adv_interval_units(uint16_t interval_ms) {
  uint32_t units = (static_cast<uint32_t>(interval_ms) * 8u) / 5u;
  if (units < 160u) units = 160u;
  if (units > 1600u) units = 1600u;
  return static_cast<uint16_t>(units);
}
