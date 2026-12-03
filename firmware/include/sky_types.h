#pragma once

#include <stdint.h>
#include <stddef.h>

/* Logical observation. Sixteen bytes, little-endian on the wire and in flash
 * payloads. Temperatures are hundredths of a degree Celsius.
 * A value of 0 with kFlagSkyInvalid / kFlagAmbientInvalid means the sample
 * was not representable in int16, not that the temperature was 0.00 C.
 * timestamp is Unix UTC when kFlagTimeValid is set. Otherwise it is RTC2
 * seconds since this boot. A clock-sync row packs that RTC second into the
 * two temperature fields and the phone-minus-logger seconds into battery_mV.
 */
constexpr int16_t kClockDriftUnknown = static_cast<int16_t>(0x8000);
struct SkyRecord {
  uint32_t sequence;
  uint32_t timestamp;
  int16_t sky_temp_centiC;
  int16_t ambient_temp_centiC;
  uint16_t battery_mV;
  uint16_t flags;
};

static_assert(sizeof(SkyRecord) == 16, "SkyRecord must be 16 bytes");

enum RecordFlags : uint16_t {
  kFlagTimeValid = 1u << 0,
  kFlagSensorError = 1u << 1,
  kFlagBatteryWarning = 1u << 2,
  kFlagBatteryCritical = 1u << 3,
  kFlagSkyInvalid = 1u << 4,
  kFlagAmbientInvalid = 1u << 5,
  kFlagNoBattery = 1u << 6,
  kFlagReboot = 1u << 7,
  kFlagClockSync = 1u << 8,
  kFlagCharging = 1u << 9,
  kFlagFastSample = 1u << 10
};

enum StatusFlags : uint8_t {
  kStatusAdvertising = 1u << 0,
  kStatusConnected = 1u << 1,
  kStatusClockValid = 1u << 2,
  kStatusSensorFault = 1u << 3,
  kStatusLowBattery = 1u << 4,
  kStatusCriticalBattery = 1u << 5,
  kStatusStorageFault = 1u << 6,
  kStatusNoBattery = 1u << 7
};

enum ErrorBits : uint32_t {
  kErrSensorComm = 1u << 0,
  kErrSensorRange = 1u << 1,
  kErrFlash = 1u << 2,
  kErrClockUnset = 1u << 3,
  kErrLowBattery = 1u << 4,
  kErrCriticalBattery = 1u << 5,
  kErrPec = 1u << 6
};

struct LoggerConfig {
  uint32_t sampling_interval_s;
  uint16_t adv_duration_s;
  uint16_t adv_interval_ms;
  uint16_t settling_ms;
  uint16_t radio_wakeup_min;
  char name[16];
};

struct LogGeometry {
  uint32_t sector_size;
  uint32_t log_base;
  uint32_t log_bytes;
};

struct ReadBatch {
  uint16_t count;
  bool gap;
  uint32_t gap_first;
  uint32_t gap_last;
  uint32_t next_sequence;
  bool done;
};

enum TempKind { kTempObject = 0, kTempAmbient = 1 };

struct TempRead {
  int16_t centi_c;
  bool stored;
  bool outside_spec;
};

struct StatusPacket {
  uint8_t protocol_version;
  uint8_t state_flags;
  int16_t sky_centi_c;
  int16_t ambient_centi_c;
  uint16_t battery_mV;
  uint16_t firmware_version;
  uint32_t record_count;
  uint32_t oldest_sequence;
  uint32_t newest_sequence;
  uint32_t unix_time;
  uint16_t seconds_to_next_sample;
  uint16_t adv_seconds_remaining;
  uint32_t error_bits;
  uint16_t sampling_interval_s;
  uint16_t reserved;
  uint32_t device_id_lo;
  uint32_t device_id_hi;
  uint16_t pad;
  uint32_t sample_unix;
  int16_t die_centi;
  uint16_t tail_pad;
  uint32_t part;
};

struct DataRequest {
  uint8_t opcode;
  uint16_t max_records;
  uint32_t sequence;
};

struct ClockCommand {
  uint32_t unix_utc;
  uint16_t metadata_version;
  uint16_t reserved;
};

constexpr uint32_t kSlotSize = 32;
constexpr uint32_t kMetaSize = 64;
constexpr uint32_t kRecordMagic = 0x534C4F47u;
constexpr uint32_t kHeaderMagic = 0x53484452u;
constexpr uint32_t kMetaMagic = 0x4D455441u;
constexpr uint16_t kCommit = 0xC0DEu;
constexpr uint32_t kOpenSequence = 0xFFFFFFFFu;
constexpr uint32_t kMaxSectors = 512;
constexpr size_t kStatusBytes = 60;
constexpr uint16_t kStatusMarkCharging = 1u;
constexpr uint16_t kStatusMarkSampleTime = 1u << 1;
constexpr size_t kConfigBytes = 32;
constexpr size_t kRequestBytes = 8;
constexpr size_t kClockBytes = 8;

constexpr uint16_t kFirmwareVersion = 3;
constexpr uint8_t kProtocolVersion = 1;
constexpr uint8_t kMlxAddress = 0x5A;
constexpr uint8_t kMlxRamAmbient = 0x06;
constexpr uint8_t kMlxRamObject = 0x07;
constexpr uint8_t kMlxSleepCommand = 0xFF;

constexpr uint8_t kOpStart = 1;
constexpr uint8_t kOpAck = 2;
constexpr uint8_t kOpAbort = 3;
constexpr uint8_t kOpErase = 4;
constexpr uint8_t kOpLive = 5;
constexpr uint8_t kOpLiveStop = 6;

constexpr uint16_t kEraseIdle = 0;
constexpr uint16_t kEraseBusy = 1;
constexpr uint16_t kEraseDone = 2;
constexpr uint16_t kEraseFailed = 3;
constexpr uint8_t kBatchData = 1;
constexpr uint8_t kBatchGap = 2;
constexpr uint8_t kBatchDone = 3;
constexpr uint8_t kBatchLive = 4;
constexpr size_t kLiveBytes = 10;

constexpr uint32_t kDefaultIntervalS = 300;
constexpr uint16_t kDefaultAdvDurationS = 30;
constexpr uint16_t kDefaultAdvIntervalMs = 250;
constexpr uint16_t kDefaultSettlingMs = 1000;
constexpr uint16_t kDefaultRadioWakeupMin = 5;
constexpr uint32_t kIntervalMinS = 30;
constexpr uint32_t kIntervalMaxS = 3600;
constexpr uint16_t kAdvDurationMinS = 5;
constexpr uint16_t kAdvDurationMaxS = 120;
constexpr uint16_t kAdvIntervalMinMs = 100;
constexpr uint16_t kAdvIntervalMaxMs = 1000;
constexpr uint16_t kSettlingMinMs = 250;
constexpr uint16_t kSettlingMaxMs = 5000;
constexpr uint16_t kRadioWakeupMinMin = 5;
constexpr uint16_t kRadioWakeupMaxMin = 1440;

/* Chosen LiPo policy, not a datasheet limit. Below 2.5 V is treated as
 * "no cell" so a USB bench setup does not look like a dead battery.
 */
constexpr uint16_t kNoBatteryMv = 2500;
constexpr uint16_t kCriticalBatteryMv = 3000;
constexpr uint16_t kWarnBatteryMv = 3400;
constexpr uint32_t kCriticalIntervalS = 900;
constexpr uint32_t kAdaptiveMinS = 5;
constexpr int32_t kAdaptiveStepCenti = 150;
constexpr uint32_t kAdaptiveRoughS = 60;
constexpr uint32_t kAdaptiveCeilingS = 60;
constexpr uint32_t kAdaptiveMemoryS = 360;

/* Uncapped gap the last rate would choose, before the lengthening limit.
 * A gap of 60 s or less means the sky moved at least about 1.5 °C per minute.
 */
inline bool adaptive_rate_is_rough(uint32_t elapsed_s, int32_t delta_centi) {
  if (delta_centi <= 0 || elapsed_s == 0) return false;
  uint64_t raw = (static_cast<uint64_t>(kAdaptiveStepCenti) * elapsed_s) /
                 static_cast<uint32_t>(delta_centi);
  if (raw == 0) raw = 1;
  return raw <= kAdaptiveRoughS;
}

/* Next gap, in seconds. At the sky's last rate of change, the sky would move
 * about 1.5 °C before the next sample. The gap lengthens by at most 3/2
 * and never passes the configured idle interval. A critical cell stays at 900 s.
 * delta_centi is the absolute sky change over elapsed_s. have_previous is false
 * for the first stored sky reading.
 */
inline uint32_t adaptive_sample_interval(uint32_t configured_s, uint32_t elapsed_s,
                                        int32_t delta_centi, bool have_previous, bool critical) {
  if (critical) return kCriticalIntervalS;
  if (configured_s == 0) configured_s = kDefaultIntervalS;
  if (!have_previous || elapsed_s == 0) return configured_s;
  uint32_t desired = configured_s;
  if (delta_centi > 0) {
    uint64_t raw = (static_cast<uint64_t>(kAdaptiveStepCenti) * elapsed_s) /
                   static_cast<uint32_t>(delta_centi);
    if (raw == 0) raw = 1;
    desired = raw > configured_s ? configured_s : static_cast<uint32_t>(raw);
  }
  const uint32_t longer = elapsed_s > (0xFFFFFFFFu / 3u) ? 0xFFFFFFFFu : (elapsed_s * 3u) / 2u;
  if (desired > longer) desired = longer;
  const uint32_t floor_s = configured_s < kAdaptiveMinS ? configured_s : kAdaptiveMinS;
  if (desired < floor_s) desired = floor_s;
  if (desired > configured_s) desired = configured_s;
  return desired;
}

/* While now_s is still before rough_until_s, keep the gap from growing past 60 s.
 * The ceiling only shortens. A critical cell is left at its 900 s gap.
 * rough_until_s of 0 means the sky has not been remembered as rough.
 */
inline uint32_t adaptive_hold_rough(uint32_t interval_s, uint32_t now_s, uint32_t rough_until_s,
                                   bool critical) {
  if (critical || rough_until_s == 0 || now_s >= rough_until_s) return interval_s;
  if (interval_s > kAdaptiveCeilingS) return kAdaptiveCeilingS;
  return interval_s;
}

void config_defaults(LoggerConfig* cfg);
void config_clamp(LoggerConfig* cfg);

LogGeometry production_geometry();
