#pragma once

#include "sky_types.h"

/* Stevenson-screen observation. Twenty bytes, little-endian on the wire
 * and in the flash payload. Temperature is 0.01 °C. Humidity is 0.01 %RH.
 * Pressure is station pressure in pascals, not reduced to sea level.
 * A zero field with the matching invalid flag means "not a measurement".
 * On a clock-sync row the temperature and humidity fields hold the RTC2
 * second, low half in temperature, and battery_mV holds phone − logger
 * seconds. 0x8000 there means the difference did not fit in int16.
 */
struct ScreenRecord {
  uint32_t sequence;
  uint32_t timestamp;
  int16_t temp_centi;
  uint16_t humidity_centi;
  uint32_t pressure_pa;
  uint16_t battery_mV;
  uint16_t flags;
};

static_assert(sizeof(ScreenRecord) == 20, "ScreenRecord must be 20 bytes");

enum ScreenFlags : uint16_t {
  kScrTimeValid = 1u << 0,
  kScrSensorError = 1u << 1,
  kScrBatteryWarning = 1u << 2,
  kScrBatteryCritical = 1u << 3,
  kScrTempInvalid = 1u << 4,
  kScrHumidityInvalid = 1u << 5,
  kScrNoBattery = 1u << 6,
  kScrReboot = 1u << 7,
  kScrClockSync = 1u << 8,
  kScrCharging = 1u << 9,
  kScrPressureInvalid = 1u << 10
};

enum ScreenStatusBits : uint8_t {
  kScrStatusAdvertising = 1u << 0,
  kScrStatusConnected = 1u << 1,
  kScrStatusClockValid = 1u << 2,
  kScrStatusSensorFault = 1u << 3,
  kScrStatusLowBattery = 1u << 4,
  kScrStatusCriticalBattery = 1u << 5,
  kScrStatusStorageFault = 1u << 6,
  kScrStatusNoBattery = 1u << 7
};

enum ScreenErrors : uint32_t {
  kScrErrSensorComm = 1u << 0,
  kScrErrSensorRange = 1u << 1,
  kScrErrFlash = 1u << 2,
  kScrErrClockUnset = 1u << 3,
  kScrErrLowBattery = 1u << 4,
  kScrErrCriticalBattery = 1u << 5,
  kScrErrWrongChip = 1u << 6
};

struct ScreenStatus {
  uint8_t protocol_version;
  uint8_t state_flags;
  int16_t temp_centi;
  uint16_t humidity_centi;
  uint32_t pressure_pa;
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
  uint16_t marks;
  uint32_t device_id_lo;
  uint32_t device_id_hi;
  uint16_t erase_state;
  uint32_t sample_unix;
  int16_t die_centi;
  uint16_t tail_pad;
  uint32_t part;
};

constexpr uint32_t kScreenRecordMagic = 0x5343524Eu;
constexpr uint32_t kScreenHeaderMagic = 0x53434844u;
constexpr uint32_t kScreenMetaMagic = 0x534D5431u;
constexpr size_t kScreenRecordBytes = 20;
constexpr size_t kScreenStatusBytes = 64;
constexpr size_t kScreenLiveBytes = 16;
constexpr uint16_t kScreenMarkCharging = 1u;
constexpr uint16_t kScreenMarkSampleTime = 1u << 1;
constexpr uint8_t kScreenProtocolVersion = 1;
constexpr uint16_t kScreenFirmwareVersion = 3;

constexpr uint16_t kScreenSettlingMinMs = 50;
constexpr uint16_t kScreenSettlingMaxMs = 500;
constexpr uint16_t kScreenSettlingDefaultMs = 100;
constexpr uint32_t kScreenDefaultIntervalS = 60;
constexpr uint16_t kScreenDefaultRadioWakeupMin = 5;
constexpr uint32_t kScreenLivePeriodMs = 5000;

/* Service 8a6f0101-4c2e-4b7a-9d15-3e6c1f2a8b40. The sky logger uses 0001,
 * so a phone looking for the sky service does not connect to this one.
 * Bluefruit wants the bytes reversed.
 */
static const uint8_t kScreenUuidService[16] = {0x40, 0x8B, 0x2A, 0x1F, 0x6C, 0x3E, 0x15, 0x9D,
                                               0x7A, 0x4B, 0x2E, 0x4C, 0x01, 0x01, 0x6F, 0x8A};
static const uint8_t kScreenUuidStatus[16] = {0x40, 0x8B, 0x2A, 0x1F, 0x6C, 0x3E, 0x15, 0x9D,
                                              0x7A, 0x4B, 0x2E, 0x4C, 0x02, 0x01, 0x6F, 0x8A};
static const uint8_t kScreenUuidRequest[16] = {0x40, 0x8B, 0x2A, 0x1F, 0x6C, 0x3E, 0x15, 0x9D,
                                               0x7A, 0x4B, 0x2E, 0x4C, 0x03, 0x01, 0x6F, 0x8A};
static const uint8_t kScreenUuidStream[16] = {0x40, 0x8B, 0x2A, 0x1F, 0x6C, 0x3E, 0x15, 0x9D,
                                              0x7A, 0x4B, 0x2E, 0x4C, 0x04, 0x01, 0x6F, 0x8A};
static const uint8_t kScreenUuidConfig[16] = {0x40, 0x8B, 0x2A, 0x1F, 0x6C, 0x3E, 0x15, 0x9D,
                                              0x7A, 0x4B, 0x2E, 0x4C, 0x05, 0x01, 0x6F, 0x8A};
static const uint8_t kScreenUuidClock[16] = {0x40, 0x8B, 0x2A, 0x1F, 0x6C, 0x3E, 0x15, 0x9D,
                                             0x7A, 0x4B, 0x2E, 0x4C, 0x06, 0x01, 0x6F, 0x8A};
