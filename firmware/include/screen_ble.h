#pragma once

#include "clock_rtc.h"
#include "screen_log.h"
#include "screen_types.h"

#include <stdint.h>

class BLECharacteristic;

class BleScreen {
 public:
  BleScreen();
  void begin(ScreenLog* log, Clock* clock);
  void start_window();
  void stop_advertising();
  bool connected() const;
  bool take_radio_release();
  bool take_erase();
  void set_erase_state(uint16_t state);
  void disconnect();
  void poll(uint16_t seconds_to_sample, uint16_t adv_seconds_remaining);
  void note_sample(const ScreenRecord& rec, uint32_t error_bits);
  bool live() const;
  void send_live(int16_t temp_centi, uint16_t humidity_centi, uint32_t pressure_pa, uint16_t flags);

 private:
  void build_status(uint16_t seconds_to_sample, uint16_t adv_seconds_remaining, bool notify = true);
  void apply_advertising();
  void handle_request(const uint8_t* data, uint16_t len);
  void send_next();
  bool send_done();
  void arm_radio_release();
  void note_activity();
  void drop_if_idle();
  uint16_t payload_budget() const;

  ScreenLog* log_;
  Clock* clock_;
  bool ready_;
  bool window_on_;
  bool transfer_on_;
  bool live_on_;
  bool wait_ack_;
  bool finish_after_ack_;
  bool release_pending_;
  uint32_t release_at_ms_;
  uint32_t activity_ms_;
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
  ScreenRecord last_sample_;
  uint32_t error_bits_;
  bool have_sample_;
  bool erase_armed_;
  uint16_t erase_state_;
  uint32_t device_lo_;
  uint32_t device_hi_;

  friend void screen_on_request(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len);
  friend void screen_on_config(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len);
  friend void screen_on_clock(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len);
  friend void screen_on_connect(uint16_t conn);
  friend void screen_on_disconnect(uint16_t conn, uint8_t reason);
};

BleScreen& ble_screen();
