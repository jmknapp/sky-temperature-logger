#include "screen_log.h"

#include "codec.h"
#include "screen_codec.h"

#include <string.h>

ScreenLog::ScreenLog()
    : flash_(nullptr),
      sector_count_(0),
      data_slots_(0),
      open_index_(-1),
      highest_gen_index_(-1),
      max_generation_(0),
      sequence_next_(1),
      boot_count_(0),
      retired_generation_(0),
      mounted_(false) {
  memset(&geo_, 0, sizeof(geo_));
  screen_config_defaults(&config_);
  memset(sectors_, 0, sizeof(sectors_));
}

bool ScreenLog::geometry_ok(const LogGeometry& geo) const {
  if (geo.sector_size < 64 || geo.sector_size > 4096) return false;
  if ((geo.sector_size % kSlotSize) != 0) return false;
  if ((geo.sector_size % kMetaSize) != 0) return false;
  if ((geo.log_base % geo.sector_size) != 0) return false;
  if ((geo.log_bytes % geo.sector_size) != 0) return false;
  if (geo.log_base < geo.sector_size * 2) return false;
  const uint32_t sectors = geo.log_bytes / geo.sector_size;
  if (sectors < 2 || sectors > kMaxSectors) return false;
  return true;
}

uint32_t ScreenLog::sector_addr(uint32_t index) const { return geo_.log_base + index * geo_.sector_size; }

uint32_t ScreenLog::data_slot_addr(uint32_t index, uint16_t slot) const {
  return sector_addr(index) + (static_cast<uint32_t>(slot) + 1u) * kSlotSize;
}

uint32_t ScreenLog::sector_last(const SectorRec& s) const {
  if (s.valid_count == 0) return 0;
  if (s.state == kSealed) return s.last_seq;
  return s.first_seq + s.valid_count - 1u;
}

bool ScreenLog::erase_index(uint32_t index) {
  if (!flash_->erase(sector_addr(index))) return false;
  SectorRec& s = sectors_[index];
  s.generation = 0;
  s.first_seq = 0;
  s.last_seq = 0;
  s.valid_count = 0;
  s.next_slot = 0;
  s.state = kBlank;
  if (open_index_ == static_cast<int>(index)) open_index_ = -1;
  return true;
}

bool ScreenLog::write_header(uint32_t index, uint32_t generation, uint32_t first_seq) {
  uint8_t raw[kSlotSize];
  pack_screen_header(generation, first_seq, raw);
  const uint32_t addr = sector_addr(index);
  if (!flash_->program(addr, raw, kSlotSize)) return false;
  uint8_t check[kSlotSize];
  if (!flash_->read(addr, check, kSlotSize) || memcmp(check, raw, kSlotSize) != 0) {
    sectors_[index].state = kGarbage;
    return false;
  }
  SectorRec& s = sectors_[index];
  s.generation = generation;
  s.first_seq = first_seq;
  s.last_seq = kOpenSequence;
  s.valid_count = 0;
  s.next_slot = 0;
  s.state = kOpen;
  open_index_ = static_cast<int>(index);
  if (generation >= max_generation_) {
    max_generation_ = generation;
    highest_gen_index_ = static_cast<int>(index);
  }
  return true;
}

bool ScreenLog::seal(uint32_t index) {
  SectorRec& s = sectors_[index];
  if (s.state == kSealed) return true;
  if (s.valid_count == 0) return erase_index(index);
  const uint32_t last = s.first_seq + s.valid_count - 1u;
  uint8_t bytes[4];
  store_u32(bytes, last);
  if (!flash_->program(sector_addr(index) + 12, bytes, 4)) return false;
  s.last_seq = last;
  s.state = kSealed;
  s.next_slot = data_slots_;
  if (open_index_ == static_cast<int>(index)) open_index_ = -1;
  return true;
}

void ScreenLog::scan_sector(uint32_t index) {
  SectorRec& s = sectors_[index];
  uint8_t raw[kSlotSize];
  if (!flash_->read(sector_addr(index), raw, kSlotSize)) {
    s.state = kGarbage;
    return;
  }
  bool blank = true;
  for (int i = 0; i < 4; ++i) {
    if (raw[i] != 0xFF) blank = false;
  }
  if (blank) {
    s.state = kBlank;
    s.valid_count = 0;
    return;
  }
  uint32_t gen = 0, first = 0, last = 0;
  if (!unpack_screen_header(raw, &gen, &first, &last)) {
    s.state = kGarbage;
    return;
  }
  s.generation = gen;
  s.first_seq = first;
  s.last_seq = last;
  if (gen >= max_generation_) {
    max_generation_ = gen;
    highest_gen_index_ = static_cast<int>(index);
  }
  if (last != kOpenSequence) {
    if (last < first) {
      s.state = kGarbage;
      return;
    }
    const uint32_t count = last - first + 1u;
    if (count == 0 || count > data_slots_) {
      s.state = kGarbage;
      return;
    }
    ScreenRecord first_rec;
    ScreenRecord last_rec;
    uint8_t a[kSlotSize];
    uint8_t b[kSlotSize];
    const bool ok_a = flash_->read(data_slot_addr(index, 0), a, kSlotSize) &&
                      unpack_screen_slot(a, &first_rec) && first_rec.sequence == first;
    const bool ok_b = flash_->read(data_slot_addr(index, static_cast<uint16_t>(count - 1u)), b, kSlotSize) &&
                      unpack_screen_slot(b, &last_rec) && last_rec.sequence == last;
    if (ok_a && ok_b) {
      s.state = kSealed;
      s.valid_count = static_cast<uint16_t>(count);
      s.next_slot = data_slots_;
      return;
    }
  }

  uint16_t n = 0;
  bool torn = false;
  uint16_t stop = data_slots_;
  for (uint16_t slot = 0; slot < data_slots_; ++slot) {
    if (!flash_->read(data_slot_addr(index, slot), raw, kSlotSize)) {
      s.state = kGarbage;
      return;
    }
    if (slot_bytes_empty(raw)) {
      stop = slot;
      break;
    }
    ScreenRecord rec;
    if (!unpack_screen_slot(raw, &rec) || rec.sequence != first + n) {
      torn = true;
      stop = slot;
      break;
    }
    n++;
    stop = static_cast<uint16_t>(slot + 1u);
  }
  s.valid_count = n;
  s.next_slot = stop;
  s.state = kOpen;
  s.last_seq = kOpenSequence;
  if (torn) {
    if (n == 0) erase_index(index);
    else seal(index);
    return;
  }
  if (n == data_slots_) seal(index);
}

void ScreenLog::resolve_open_sectors() {
  int keep = -1;
  for (uint32_t i = 0; i < sector_count_; ++i) {
    if (sectors_[i].state != kOpen) continue;
    if (keep < 0 || sectors_[i].generation > sectors_[keep].generation) {
      if (keep >= 0) {
        if (sectors_[keep].valid_count == 0) erase_index(static_cast<uint32_t>(keep));
        else seal(static_cast<uint32_t>(keep));
      }
      keep = static_cast<int>(i);
    } else {
      if (sectors_[i].valid_count == 0) erase_index(i);
      else seal(i);
    }
  }
  open_index_ = keep;
}

int ScreenLog::pick_sector() const {
  int blank = -1;
  int garbage = -1;
  int oldest = -1;
  uint32_t oldest_seq = 0xFFFFFFFFu;
  const uint32_t start =
      highest_gen_index_ < 0 ? 0u : static_cast<uint32_t>(highest_gen_index_ + 1) % sector_count_;
  for (uint32_t n = 0; n < sector_count_; ++n) {
    const uint32_t i = (start + n) % sector_count_;
    if (static_cast<int>(i) == open_index_) continue;
    if (sectors_[i].state == kBlank && blank < 0) blank = static_cast<int>(i);
    if (sectors_[i].state == kGarbage && garbage < 0) garbage = static_cast<int>(i);
    if (sectors_[i].state == kSealed && sectors_[i].valid_count > 0 && sectors_[i].first_seq < oldest_seq) {
      oldest_seq = sectors_[i].first_seq;
      oldest = static_cast<int>(i);
    }
  }
  if (blank >= 0) return blank;
  if (garbage >= 0) return garbage;
  return oldest;
}

bool ScreenLog::open_new_sector(uint32_t first_seq) {
  const int idx = pick_sector();
  if (idx < 0) return false;
  if (sectors_[idx].state != kBlank) {
    if (!erase_index(static_cast<uint32_t>(idx))) return false;
  }
  uint32_t gen = max_generation_ + 1u;
  if (gen == 0u || gen == 0xFFFFFFFFu) gen = 1u;
  return write_header(static_cast<uint32_t>(idx), gen, first_seq);
}

bool ScreenLog::load_meta() {
  screen_config_defaults(&config_);
  boot_count_ = 0;
  uint32_t best_gen = 0;
  bool found = false;
  LoggerConfig best = config_;
  uint32_t best_boot = 0;
  uint32_t best_retired = 0;
  const uint32_t per = geo_.sector_size / kMetaSize;
  for (uint32_t sec = 0; sec < 2; ++sec) {
    for (uint32_t slot = 0; slot < per; ++slot) {
      uint8_t raw[kMetaSize];
      const uint32_t addr = sec * geo_.sector_size + slot * kMetaSize;
      if (!flash_->read(addr, raw, kMetaSize)) continue;
      if (load_u32(raw) != kScreenMetaMagic) continue;
      if (load_u16(raw + 42) != kCommit) continue;
      if (crc16_ccitt(raw, 40) != load_u16(raw + 40)) continue;
      const uint32_t gen = load_u32(raw + 4);
      if (!found || gen >= best_gen) {
        found = true;
        best_gen = gen;
        best_boot = load_u32(raw + 8);
        best.sampling_interval_s = load_u32(raw + 12);
        best.adv_duration_s = load_u16(raw + 16);
        best.adv_interval_ms = load_u16(raw + 18);
        best.settling_ms = load_u16(raw + 20);
        best.radio_wakeup_min = load_u16(raw + 22);
        memcpy(best.name, raw + 24, 16);
        best.name[15] = '\0';
        screen_config_clamp(&best);
        const uint32_t retired = load_u32(raw + 44);
        best_retired = retired == 0xFFFFFFFFu ? 0u : retired;
        max_generation_ = gen > max_generation_ ? gen : max_generation_;
      }
    }
  }
  if (found) {
    config_ = best;
    boot_count_ = best_boot;
    retired_generation_ = best_retired;
  }
  return true;
}

bool ScreenLog::save_meta() {
  const uint32_t per = geo_.sector_size / kMetaSize;
  int best_sec = -1;
  uint32_t best_slot = 0;
  uint32_t best_gen = 0;
  bool found = false;
  for (uint32_t sec = 0; sec < 2; ++sec) {
    for (uint32_t slot = 0; slot < per; ++slot) {
      uint8_t raw[kMetaSize];
      const uint32_t addr = sec * geo_.sector_size + slot * kMetaSize;
      if (!flash_->read(addr, raw, kMetaSize)) return false;
      if (load_u32(raw) == 0xFFFFFFFFu) break;
      if (load_u32(raw) != kScreenMetaMagic || load_u16(raw + 42) != kCommit) continue;
      if (crc16_ccitt(raw, 40) != load_u16(raw + 40)) continue;
      const uint32_t gen = load_u32(raw + 4);
      if (!found || gen >= best_gen) {
        found = true;
        best_gen = gen;
        best_sec = static_cast<int>(sec);
        best_slot = slot;
      }
    }
  }

  uint32_t target_sec = 0;
  uint32_t target_slot = 0;
  if (!found) {
    uint8_t probe[4];
    if (!flash_->read(0, probe, 4)) return false;
    if (probe[0] != 0xFF || probe[1] != 0xFF || probe[2] != 0xFF || probe[3] != 0xFF) {
      if (!flash_->erase(0)) return false;
    }
    target_sec = 0;
    target_slot = 0;
  } else if (best_slot + 1u < per) {
    target_sec = static_cast<uint32_t>(best_sec);
    target_slot = best_slot + 1u;
  } else {
    target_sec = static_cast<uint32_t>(1 - best_sec);
    target_slot = 0;
    if (!flash_->erase(target_sec * geo_.sector_size)) return false;
  }

  uint8_t raw[kMetaSize];
  memset(raw, 0xFF, sizeof(raw));
  const uint32_t gen = best_gen + 1u == 0 ? 1u : best_gen + 1u;
  store_u32(raw + 0, kScreenMetaMagic);
  store_u32(raw + 4, gen);
  store_u32(raw + 8, boot_count_);
  store_u32(raw + 12, config_.sampling_interval_s);
  store_u16(raw + 16, config_.adv_duration_s);
  store_u16(raw + 18, config_.adv_interval_ms);
  store_u16(raw + 20, config_.settling_ms);
  store_u16(raw + 22, config_.radio_wakeup_min);
  memcpy(raw + 24, config_.name, 16);
  store_u32(raw + 44, retired_generation_);
  store_u16(raw + 40, crc16_ccitt(raw, 40));
  store_u16(raw + 42, kCommit);
  const uint32_t addr = target_sec * geo_.sector_size + target_slot * kMetaSize;
  return flash_->program(addr, raw, kMetaSize);
}

bool ScreenLog::mount(FlashDevice& flash, const LogGeometry& geo) {
  flash_ = &flash;
  geo_ = geo;
  mounted_ = false;
  open_index_ = -1;
  highest_gen_index_ = -1;
  max_generation_ = 0;
  sequence_next_ = 1;
  boot_count_ = 0;
  retired_generation_ = 0;
  memset(sectors_, 0, sizeof(sectors_));
  if (!geometry_ok(geo)) return false;
  if (flash.sector_size() != geo.sector_size) return false;
  if (flash.size() < geo.log_base + geo.log_bytes) return false;

  sector_count_ = geo.log_bytes / geo.sector_size;
  data_slots_ = static_cast<uint16_t>(geo.sector_size / kSlotSize - 1u);
  for (uint32_t i = 0; i < sector_count_; ++i) scan_sector(i);
  resolve_open_sectors();
  if (!load_meta()) return false;
  retire_sectors();
  recompute_sequence();
  if (open_index_ >= 0 && sectors_[open_index_].valid_count == 0 &&
      sectors_[open_index_].first_seq != sequence_next_) {
    erase_index(static_cast<uint32_t>(open_index_));
  }
  boot_count_++;
  if (!save_meta()) return false;
  mounted_ = true;
  return true;
}

void ScreenLog::retire_sectors() {
  if (retired_generation_ == 0) return;
  for (uint32_t i = 0; i < sector_count_; ++i) {
    if (sectors_[i].generation == 0 || sectors_[i].generation > retired_generation_) continue;
    sectors_[i].state = kGarbage;
    sectors_[i].valid_count = 0;
    if (open_index_ == static_cast<int>(i)) open_index_ = -1;
  }
}

void ScreenLog::recompute_sequence() {
  uint32_t newest = 0;
  for (uint32_t i = 0; i < sector_count_; ++i) {
    if (sectors_[i].valid_count == 0) continue;
    if (sectors_[i].state != kSealed && sectors_[i].state != kOpen) continue;
    const uint32_t last = sector_last(sectors_[i]);
    if (last > newest) newest = last;
  }
  sequence_next_ = newest == 0 ? 1u : newest + 1u;
}

bool ScreenLog::clear_records() {
  if (!mounted_) return false;
  retired_generation_ = max_generation_;
  if (!save_meta()) return false;
  retire_sectors();
  recompute_sequence();
  open_index_ = -1;
  return true;
}

bool ScreenLog::append(ScreenRecord rec) {
  if (!mounted_) return false;
  rec.sequence = sequence_next_;
  if (open_index_ < 0) {
    if (!open_new_sector(sequence_next_)) return false;
  }
  SectorRec& s = sectors_[open_index_];
  if (s.next_slot >= data_slots_) {
    if (!seal(static_cast<uint32_t>(open_index_))) return false;
    if (!open_new_sector(sequence_next_)) return false;
  }
  SectorRec& live = sectors_[open_index_];
  const uint32_t addr = data_slot_addr(static_cast<uint32_t>(open_index_), live.next_slot);
  uint8_t probe[kSlotSize];
  if (!flash_->read(addr, probe, kSlotSize)) return false;
  if (!slot_bytes_empty(probe)) {
    if (!seal(static_cast<uint32_t>(open_index_))) return false;
    return false;
  }
  uint8_t raw[kSlotSize];
  pack_screen_slot(rec, raw);
  if (!flash_->program(addr, raw, kSlotSize)) {
    seal(static_cast<uint32_t>(open_index_));
    return false;
  }
  uint8_t check[kSlotSize];
  if (!flash_->read(addr, check, kSlotSize) || memcmp(check, raw, kSlotSize) != 0) {
    seal(static_cast<uint32_t>(open_index_));
    return false;
  }
  live.valid_count++;
  live.next_slot++;
  sequence_next_++;
  if (live.next_slot >= data_slots_) {
    if (!seal(static_cast<uint32_t>(open_index_))) return false;
  }
  return true;
}

bool ScreenLog::append_event(uint16_t event_flags, uint32_t timestamp, bool time_valid) {
  ScreenRecord rec;
  memset(&rec, 0, sizeof(rec));
  rec.timestamp = timestamp;
  rec.flags = static_cast<uint16_t>(event_flags | kScrTempInvalid | kScrHumidityInvalid | kScrPressureInvalid);
  if (time_valid) rec.flags = static_cast<uint16_t>(rec.flags | kScrTimeValid);
  return append(rec);
}

bool ScreenLog::append_clock_sync(uint32_t unix_utc, uint32_t rtc_s, int16_t drift_s, bool drift_known) {
  ScreenRecord rec;
  memset(&rec, 0, sizeof(rec));
  rec.timestamp = unix_utc;
  rec.temp_centi = static_cast<int16_t>(rtc_s & 0xFFFFu);
  rec.humidity_centi = static_cast<uint16_t>((rtc_s >> 16) & 0xFFFFu);
  if (drift_known) rec.battery_mV = static_cast<uint16_t>(drift_s);
  rec.flags = static_cast<uint16_t>(kScrClockSync | kScrTempInvalid | kScrHumidityInvalid | kScrPressureInvalid |
                                    kScrTimeValid);
  return append(rec);
}

uint32_t ScreenLog::count() const {
  uint32_t n = 0;
  for (uint32_t i = 0; i < sector_count_; ++i) {
    if (sectors_[i].state == kSealed || sectors_[i].state == kOpen) n += sectors_[i].valid_count;
  }
  return n;
}

uint32_t ScreenLog::capacity() const { return sector_count_ * data_slots_; }

uint32_t ScreenLog::oldest() const {
  uint32_t best = 0;
  bool any = false;
  for (uint32_t i = 0; i < sector_count_; ++i) {
    if (sectors_[i].valid_count == 0) continue;
    if (sectors_[i].state != kSealed && sectors_[i].state != kOpen) continue;
    if (!any || sectors_[i].first_seq < best) {
      best = sectors_[i].first_seq;
      any = true;
    }
  }
  return any ? best : 0;
}

uint32_t ScreenLog::newest() const {
  uint32_t best = 0;
  for (uint32_t i = 0; i < sector_count_; ++i) {
    if (sectors_[i].valid_count == 0) continue;
    if (sectors_[i].state != kSealed && sectors_[i].state != kOpen) continue;
    const uint32_t last = sector_last(sectors_[i]);
    if (last > best) best = last;
  }
  return best;
}

int ScreenLog::find_record(uint32_t sequence, ScreenRecord* rec) const {
  for (uint32_t i = 0; i < sector_count_; ++i) {
    const SectorRec& s = sectors_[i];
    if (s.valid_count == 0) continue;
    if (s.state != kSealed && s.state != kOpen) continue;
    if (sequence < s.first_seq) continue;
    const uint32_t last = sector_last(s);
    if (sequence > last) continue;
    const uint16_t slot = static_cast<uint16_t>(sequence - s.first_seq);
    uint8_t raw[kSlotSize];
    if (!flash_->read(data_slot_addr(i, slot), raw, kSlotSize)) return -1;
    if (!unpack_screen_slot(raw, rec)) return 0;
    return rec->sequence == sequence ? 1 : 0;
  }
  return 0;
}

uint32_t ScreenLog::next_present(uint32_t sequence) const {
  uint32_t best = 0;
  for (uint32_t i = 0; i < sector_count_; ++i) {
    const SectorRec& s = sectors_[i];
    if (s.valid_count == 0) continue;
    if (s.state != kSealed && s.state != kOpen) continue;
    const uint32_t last = sector_last(s);
    if (last < sequence) continue;
    uint32_t candidate = s.first_seq >= sequence ? s.first_seq : sequence;
    if (candidate > last) continue;
    if (best == 0 || candidate < best) best = candidate;
  }
  return best;
}

bool ScreenLog::read_from(uint32_t start_seq, uint16_t max_count, ScreenRecord* out, ReadBatch* result) {
  memset(result, 0, sizeof(*result));
  result->next_sequence = start_seq;
  if (!mounted_ || max_count == 0) {
    result->done = true;
    return mounted_;
  }
  if (count() == 0) {
    result->done = true;
    return true;
  }
  const uint32_t old_seq = oldest();
  const uint32_t new_seq = newest();
  if (start_seq > new_seq) {
    result->done = true;
    return true;
  }
  if (start_seq < old_seq) {
    result->gap = true;
    result->gap_first = start_seq;
    result->gap_last = old_seq - 1u;
    result->next_sequence = old_seq;
    return true;
  }
  uint32_t expect = start_seq;
  uint16_t n = 0;
  while (n < max_count && expect <= new_seq) {
    ScreenRecord rec;
    const int found = find_record(expect, &rec);
    if (found < 0) return false;
    if (found == 0) {
      if (n > 0) break;
      const uint32_t nxt = next_present(expect + 1u);
      if (nxt == 0 || nxt > new_seq) {
        result->done = true;
        return true;
      }
      result->gap = true;
      result->gap_first = expect;
      result->gap_last = nxt - 1u;
      result->next_sequence = nxt;
      return true;
    }
    out[n++] = rec;
    expect++;
  }
  result->count = n;
  result->next_sequence = expect;
  result->done = expect > new_seq;
  return true;
}

bool ScreenLog::set_config(const LoggerConfig& cfg) {
  if (!mounted_) return false;
  config_ = cfg;
  screen_config_clamp(&config_);
  return save_meta();
}
