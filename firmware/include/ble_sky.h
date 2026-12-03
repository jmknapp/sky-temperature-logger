#pragma once

#include "clock_rtc.h"
#include "ring_log.h"
#include "sky_types.h"

#include <stdint.h>

class BLECharacteristic;

class BleSky {
 public:
  BleSky();
  void begin(RingLog* log, Clock* clock);
  void start_window();
  void stop_advertising();
  bool connected() const;
  /* True once, after a finished sync has had time to deliver its done packet. */
  bool take_radio_release();
  bool take_erase();
  void set_erase_state(uint16_t state);
  void disconnect();
  void poll(uint16_t seconds_to_sample, uint16_t adv_seconds_remaining);
  void note_sample(const SkyRecord& rec, uint32_t error_bits);
  /* True while the phone has asked for once-a-second readings and the link is up. */
  bool live() const;
  void send_live(int16_t sky_centi, int16_t ambient_centi, uint8_t flags);

 private:
  void build_status(uint16_t seconds_to_sample, uint16_t adv_seconds_remaining, bool notify = true);
  void apply_advertising();
  void handle_request(const uint8_t* data, uint16_t len);
  void send_next();
  bool send_done();
  void arm_radio_release();
  uint16_t payload_budget() const;

  RingLog* log_;
  Clock* clock_;
  bool ready_;
  bool window_on_;
  bool transfer_on_;
  bool live_on_;
  bool wait_ack_;
  bool finish_after_ack_;
  bool release_pending_;
  uint32_t release_at_ms_;
  uint16_t conn_;
  uint32_t cursor_;
  uint32_t ack_expect_;
  uint32_t pending_next_;
  uint16_t max_records_;
  uint16_t sent_;
  uint8_t retries_;
  uint32_t ack_deadline_ms_;
  uint16_t last_len_;
  uint8_t last_packet_[180];
  SkyRecord last_sample_;
  uint32_t error_bits_;
  bool have_sample_;
  bool erase_armed_;
  uint16_t erase_state_;
  uint32_t device_lo_;
  uint32_t device_hi_;

  friend void ble_on_request(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len);
  friend void ble_on_config(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len);
  friend void ble_on_clock(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len);
  friend void ble_on_connect(uint16_t conn);
  friend void ble_on_disconnect(uint16_t conn, uint8_t reason);
};

BleSky& ble_instance();
