#pragma once

#include "flash_device.h"
#include "sky_types.h"

/* Append-only sector log.
 * Each erase sector starts with a 32-byte header (generation, first sequence,
 * last sequence). Last sequence stays erased (0xFFFFFFFF) until the sector is
 * sealed. Records follow as 32-byte slots: 16-byte SkyRecord plus CRC.
 * Config and boot count live in two append-only meta sectors and are not
 * rewritten in place. One RingLog at a time; the sector table is inside the
 * object (~12 KB) and should be a global on the nRF52840, not a stack local.
 */
class RingLog {
 public:
  RingLog();
  bool mount(FlashDevice& flash, const LogGeometry& geo);
  bool append(SkyRecord rec);
  bool append_event(uint16_t event_flags, uint32_t timestamp, bool time_valid);
  bool append_clock_sync(uint32_t unix_utc, uint32_t rtc_s, int16_t drift_s, bool drift_known);

  uint32_t count() const;
  uint32_t capacity() const;
  uint32_t oldest() const;
  uint32_t newest() const;
  bool read_from(uint32_t start_seq, uint16_t max_count, SkyRecord* out, ReadBatch* result);

  const LoggerConfig& config() const { return config_; }
  bool set_config(const LoggerConfig& cfg);
  uint32_t boot_count() const { return boot_count_; }
  bool storage_ok() const { return mounted_; }
  /* Forgets every sample by advancing the live generation. The bytes stay until a
   * later sample reuses the sector. Config and boot count stay.
   */
  bool clear_records();

 private:
  enum SectorState : uint8_t { kBlank = 0, kOpen = 1, kSealed = 2, kGarbage = 3 };

  struct SectorRec {
    uint32_t generation;
    uint32_t first_seq;
    uint32_t last_seq;
    uint16_t valid_count;
    uint16_t next_slot;
    uint8_t state;
  };

  bool geometry_ok(const LogGeometry& geo) const;
  uint32_t sector_addr(uint32_t index) const;
  uint32_t data_slot_addr(uint32_t index, uint16_t slot) const;
  bool erase_index(uint32_t index);
  bool write_header(uint32_t index, uint32_t generation, uint32_t first_seq);
  bool seal(uint32_t index);
  void scan_sector(uint32_t index);
  void resolve_open_sectors();
  int pick_sector() const;
  bool open_new_sector(uint32_t first_seq);
  bool load_meta();
  bool save_meta();
  void retire_sectors();
  void recompute_sequence();
  int find_record(uint32_t sequence, SkyRecord* rec) const;
  uint32_t next_present(uint32_t sequence) const;
  uint32_t sector_last(const SectorRec& s) const;

  FlashDevice* flash_;
  LogGeometry geo_;
  uint32_t sector_count_;
  uint16_t data_slots_;
  int open_index_;
  int highest_gen_index_;
  uint32_t max_generation_;
  uint32_t sequence_next_;
  uint32_t boot_count_;
  uint32_t retired_generation_;
  bool mounted_;
  LoggerConfig config_;
  SectorRec sectors_[kMaxSectors];
};
