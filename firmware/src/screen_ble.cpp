#include "screen_ble.h"

#include "codec.h"
#include "screen_codec.h"

#include <Arduino.h>
#include <bluefruit.h>
#include <string.h>

namespace {
constexpr uint16_t kInvalidConn = 0xFFFF;
constexpr uint8_t kMaxRetries = 3;
constexpr uint32_t kAckTimeoutMs = 2000;
constexpr uint32_t kReleaseDelayMs = 500;
bool g_die_live = false;

bool nrf_die_centi(int16_t* out) {
  if (!g_die_live) return false;
  static int16_t cached = 0;
  static uint32_t cached_ms = 0;
  static bool have = false;
  if (have && static_cast<uint32_t>(millis() - cached_ms) < 10000) {
    *out = cached;
    return true;
  }
  /* The SoftDevice owns the temperature peripheral. Reading it directly
   * stalls or resets the chip. This call blocks for about 50 us. */
  int32_t quarters = 0;
  if (sd_temp_get(&quarters) != NRF_SUCCESS) return false;
  int32_t centi = quarters * 25;
  if (centi > 32767) centi = 32767;
  if (centi < -32768) centi = -32768;
  cached = static_cast<int16_t>(centi);
  cached_ms = millis();
  have = true;
  *out = cached;
  return true;
}
constexpr uint32_t kLinkIdleMs = 60000;

BLEService g_service(kScreenUuidService);
BLECharacteristic g_status(kScreenUuidStatus);
BLECharacteristic g_request(kScreenUuidRequest);
BLECharacteristic g_stream(kScreenUuidStream);
BLECharacteristic g_config(kScreenUuidConfig);
BLECharacteristic g_clock(kScreenUuidClock);

SecureMode_t read_mode() {
#if SKY_BLE_OPEN
  return SECMODE_OPEN;
#else
  return SECMODE_ENC_NO_MITM;
#endif
}

SecureMode_t write_mode() {
#if SKY_BLE_OPEN
  return SECMODE_OPEN;
#else
  return SECMODE_ENC_NO_MITM;
#endif
}
}  // namespace

static BleScreen g_screen_ble;
BleScreen& ble_screen() { return g_screen_ble; }

void screen_on_connect(uint16_t conn) {
  g_screen_ble.conn_ = conn;
  g_screen_ble.note_activity();
  if (Serial) Serial.println("ble: connected");
  BLEConnection* link = Bluefruit.Connection(conn);
  if (link) {
    link->setTxPower(8);
    link->requestMtuExchange(247);
  }
}

void screen_on_disconnect(uint16_t conn, uint8_t reason) {
  (void)conn;
  if (Serial) {
    Serial.print("ble: disconnect reason=0x");
    Serial.println(reason, HEX);
  }
  g_screen_ble.conn_ = kInvalidConn;
  g_screen_ble.transfer_on_ = false;
  g_screen_ble.live_on_ = false;
  g_screen_ble.wait_ack_ = false;
  if (g_screen_ble.window_on_) g_screen_ble.apply_advertising();
}

void screen_on_request(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len) {
  (void)conn;
  (void)chr;
  g_screen_ble.handle_request(data, len);
}

void screen_on_config(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len) {
  (void)conn;
  (void)chr;
  if (len < kConfigBytes || g_screen_ble.log_ == nullptr) return;
  LoggerConfig cfg;
  unpack_screen_config(data, &cfg);
  g_screen_ble.note_activity();
  g_screen_ble.log_->set_config(cfg);
  Bluefruit.setName(g_screen_ble.log_->config().name);
  uint8_t raw[kConfigBytes];
  pack_config(g_screen_ble.log_->config(), raw);
  g_config.write(raw, kConfigBytes);
}

void screen_on_clock(uint16_t conn, BLECharacteristic* chr, uint8_t* data, uint16_t len) {
  (void)conn;
  (void)chr;
  if (len < kClockBytes || g_screen_ble.clock_ == nullptr || g_screen_ble.log_ == nullptr) return;
  ClockCommand cmd;
  if (!unpack_clock(data, &cmd)) return;
  g_screen_ble.note_activity();
  Clock* clock = g_screen_ble.clock_;
  const bool had_time = clock->valid();
  const uint32_t rtc_s = clock->rtc_seconds();
  int16_t drift = 0;
  if (had_time) {
    const int32_t delta = static_cast<int32_t>(cmd.unix_utc - clock->now_unix());
    drift = (delta > 32767 || delta < -32767) ? kClockDriftUnknown : static_cast<int16_t>(delta);
  }
  clock->sync(cmd.unix_utc);
  g_screen_ble.log_->append_clock_sync(cmd.unix_utc, rtc_s, drift, had_time);
}

BleScreen::BleScreen()
    : log_(nullptr),
      clock_(nullptr),
      ready_(false),
      window_on_(false),
      transfer_on_(false),
      live_on_(false),
      wait_ack_(false),
      finish_after_ack_(false),
      release_pending_(false),
      release_at_ms_(0),
      activity_ms_(0),
      conn_(kInvalidConn),
      cursor_(1),
      ack_expect_(0),
      pending_next_(1),
      max_records_(0),
      sent_(0),
      retries_(0),
      ack_deadline_ms_(0),
      last_len_(0),
      error_bits_(kScrErrClockUnset),
      have_sample_(false),
      erase_armed_(false),
      erase_state_(kEraseIdle),
      device_lo_(0),
      device_hi_(0) {
  memset(&last_sample_, 0, sizeof(last_sample_));
  memset(last_packet_, 0, sizeof(last_packet_));
}

void BleScreen::begin(ScreenLog* log, Clock* clock) {
  log_ = log;
  clock_ = clock;
  device_lo_ = NRF_FICR->DEVICEID[0];
  device_hi_ = NRF_FICR->DEVICEID[1];

  Bluefruit.configPrphBandwidth(BANDWIDTH_HIGH);
  Bluefruit.begin();
  /* Distinct from the sky logger's static address, so a phone can bond to both. */
  ble_gap_addr_t addr;
  addr.addr_type = BLE_GAP_ADDR_TYPE_RANDOM_STATIC;
  addr.addr[0] = 0x41;
  addr.addr[1] = 0x53;
  addr.addr[2] = 0x63;
  addr.addr[3] = 0x72;
  addr.addr[4] = 0x01;
  addr.addr[5] = 0xC0;
  sd_ble_gap_addr_set(&addr);
  Bluefruit.setTxPower(8);
  Bluefruit.setName(log_->config().name);
  Bluefruit.Security.setIOCaps(false, false, false);
  Bluefruit.Security.setMITM(false);
  Bluefruit.Periph.setConnectCallback(screen_on_connect);
  Bluefruit.Periph.setDisconnectCallback(screen_on_disconnect);
  Bluefruit.Periph.setConnInterval(12, 24);
  Bluefruit.Periph.setConnSupervisionTimeout(400);
  Bluefruit.autoConnLed(false);

  const SecureMode_t rd = read_mode();
  const SecureMode_t wr = write_mode();
  g_service.begin();

  g_status.setPermission(rd, SECMODE_NO_ACCESS);
  g_status.setProperties(CHR_PROPS_READ | CHR_PROPS_NOTIFY);
  g_status.setFixedLen(kScreenStatusBytes);
  g_status.begin();

  g_request.setPermission(SECMODE_NO_ACCESS, wr);
  g_request.setProperties(CHR_PROPS_WRITE);
  g_request.setFixedLen(kRequestBytes);
  g_request.setWriteCallback(screen_on_request);
  g_request.begin();

  g_stream.setPermission(rd, SECMODE_NO_ACCESS);
  g_stream.setProperties(CHR_PROPS_NOTIFY);
  g_stream.setMaxLen(180);
  g_stream.begin();

  g_config.setPermission(rd, wr);
  g_config.setProperties(CHR_PROPS_READ | CHR_PROPS_WRITE);
  g_config.setFixedLen(kConfigBytes);
  g_config.setWriteCallback(screen_on_config);
  g_config.begin();

  g_clock.setPermission(SECMODE_NO_ACCESS, wr);
  g_clock.setProperties(CHR_PROPS_WRITE);
  g_clock.setFixedLen(kClockBytes);
  g_clock.setWriteCallback(screen_on_clock);
  g_clock.begin();

  Bluefruit.Advertising.addFlags(BLE_GAP_ADV_FLAGS_LE_ONLY_GENERAL_DISC_MODE);
  Bluefruit.Advertising.addTxPower();
  Bluefruit.Advertising.addService(g_service);
  Bluefruit.ScanResponse.addName();
  Bluefruit.Advertising.restartOnDisconnect(false);

  uint8_t cfg[kConfigBytes];
  pack_config(log_->config(), cfg);
  g_config.write(cfg, kConfigBytes);
  build_status(0, 0);
  ready_ = true;
  g_die_live = true;
}

bool BleScreen::connected() const { return conn_ != kInvalidConn && Bluefruit.connected(); }

bool BleScreen::take_erase() {
  if (!erase_armed_) return false;
  erase_armed_ = false;
  return true;
}

void BleScreen::set_erase_state(uint16_t state) { erase_state_ = state; }

void BleScreen::apply_advertising() {
  if (!ready_ || !window_on_ || Bluefruit.connected()) return;
  const uint16_t units = adv_interval_units(log_->config().adv_interval_ms);
  Bluefruit.setName(log_->config().name);
  Bluefruit.Advertising.setInterval(units, units);
  Bluefruit.Advertising.setFastTimeout(0);
  if (!Bluefruit.Advertising.isRunning()) Bluefruit.Advertising.start(0);
}

void BleScreen::start_window() {
  window_on_ = true;
  apply_advertising();
}

void BleScreen::stop_advertising() {
  window_on_ = false;
  if (ready_) Bluefruit.Advertising.stop();
}

bool BleScreen::take_radio_release() {
  if (!release_pending_) return false;
  if ((int32_t)(millis() - release_at_ms_) < 0) return false;
  release_pending_ = false;
  return true;
}

void BleScreen::disconnect() {
  if (!connected()) return;
  BLEConnection* link = Bluefruit.Connection(conn_);
  if (link) link->disconnect();
}

void BleScreen::arm_radio_release() {
  release_pending_ = true;
  release_at_ms_ = millis() + kReleaseDelayMs;
}

void BleScreen::note_sample(const ScreenRecord& rec, uint32_t error_bits) {
  last_sample_ = rec;
  error_bits_ = error_bits;
  have_sample_ = true;
}

bool BleScreen::live() const { return live_on_ && connected(); }

void BleScreen::send_live(int16_t temp_centi, uint16_t humidity_centi, uint32_t pressure_pa, uint16_t flags) {
  if (!live_on_ || transfer_on_ || !connected()) return;
  uint8_t raw[kScreenLiveBytes];
  pack_screen_live(temp_centi, humidity_centi, pressure_pa, flags, millis(), raw);
  g_stream.notify(raw, kScreenLiveBytes);
}

void BleScreen::build_status(uint16_t seconds_to_sample, uint16_t adv_seconds_remaining, bool notify) {
  ScreenStatus s;
  memset(&s, 0, sizeof(s));
  s.protocol_version = kScreenProtocolVersion;
  s.firmware_version = kScreenFirmwareVersion;
  s.device_id_lo = device_lo_;
  s.device_id_hi = device_hi_;
  s.seconds_to_next_sample = seconds_to_sample;
  s.adv_seconds_remaining = window_on_ ? adv_seconds_remaining : 0;
  if (window_on_ && Bluefruit.Advertising.isRunning()) s.state_flags |= kScrStatusAdvertising;
  if (connected()) s.state_flags |= kScrStatusConnected;
  if (clock_ && clock_->valid()) {
    s.unix_time = clock_->now_unix();
    s.state_flags |= kScrStatusClockValid;
    error_bits_ &= ~static_cast<uint32_t>(kScrErrClockUnset);
  } else {
    s.error_bits |= kScrErrClockUnset;
  }
  if (log_ && log_->storage_ok()) {
    s.record_count = log_->count();
    s.oldest_sequence = log_->oldest();
    s.newest_sequence = log_->newest();
    s.sampling_interval_s = static_cast<uint16_t>(log_->config().sampling_interval_s);
  } else {
    s.state_flags |= kScrStatusStorageFault;
    s.error_bits |= kScrErrFlash;
  }
  if (have_sample_) {
    s.temp_centi = last_sample_.temp_centi;
    s.humidity_centi = last_sample_.humidity_centi;
    s.pressure_pa = last_sample_.pressure_pa;
    s.battery_mV = last_sample_.battery_mV;
    if (last_sample_.flags & kScrSensorError) s.state_flags |= kScrStatusSensorFault;
    if (last_sample_.flags & kScrBatteryWarning) s.state_flags |= kScrStatusLowBattery;
    if (last_sample_.flags & kScrBatteryCritical) s.state_flags |= kScrStatusCriticalBattery;
    if (last_sample_.flags & kScrNoBattery) s.state_flags |= kScrStatusNoBattery;
    if (last_sample_.flags & kScrCharging) s.marks |= kScreenMarkCharging;
    if (last_sample_.flags & kScrTimeValid) {
      s.marks |= kScreenMarkSampleTime;
      s.sample_unix = last_sample_.timestamp;
    } else if (clock_ && clock_->valid() && s.unix_time != 0) {
      const uint32_t now_rtc = clock_->rtc_seconds();
      const uint32_t sample_rtc = last_sample_.timestamp;
      if (now_rtc >= sample_rtc && s.unix_time >= now_rtc - sample_rtc) {
        s.sample_unix = s.unix_time - (now_rtc - sample_rtc);
        s.marks |= kScreenMarkSampleTime;
      }
    }
  }
  s.error_bits |= error_bits_;
  s.erase_state = erase_state_;
  int16_t die = 0;
  if (nrf_die_centi(&die)) {
    s.die_centi = die;
    s.tail_pad = 1;
  }
  s.part = NRF_FICR->INFO.PART;
  uint8_t raw[kScreenStatusBytes];
  pack_screen_status(s, raw);
  g_status.write(raw, kScreenStatusBytes);
  if (notify && connected() && payload_budget() >= kScreenStatusBytes) g_status.notify(raw, kScreenStatusBytes);
}

uint16_t BleScreen::payload_budget() const {
  uint16_t mtu = 23;
  if (conn_ != kInvalidConn) {
    BLEConnection* link = Bluefruit.Connection(conn_);
    if (link && link->getMtu() > mtu) mtu = link->getMtu();
  }
  uint16_t budget = mtu > 3 ? static_cast<uint16_t>(mtu - 3) : 20;
  if (budget > sizeof(last_packet_)) budget = sizeof(last_packet_);
  return budget;
}

void BleScreen::handle_request(const uint8_t* data, uint16_t len) {
  if (len < kRequestBytes || log_ == nullptr) return;
  DataRequest req;
  if (!unpack_request(data, &req)) return;
  note_activity();
  if (Serial) {
    Serial.print("ble: request op=");
    Serial.println(req.opcode);
  }
  if (req.opcode == kOpLiveStop) {
    live_on_ = false;
    return;
  }
  if (req.opcode == kOpLive) {
    if (erase_state_ == kEraseBusy) return;
    transfer_on_ = false;
    wait_ack_ = false;
    live_on_ = true;
    return;
  }
  if (req.opcode == kOpErase) {
    live_on_ = false;
    transfer_on_ = false;
    wait_ack_ = false;
    if (erase_state_ == kEraseBusy) return;
    erase_state_ = kEraseBusy;
    erase_armed_ = true;
    build_status(0, 0, false);
    if (Serial) Serial.println("erase: requested");
    return;
  }
  if (req.opcode == kOpAbort) {
    transfer_on_ = false;
    wait_ack_ = false;
    return;
  }
  if (req.opcode == kOpAck) {
    if (transfer_on_ && wait_ack_ && req.sequence >= ack_expect_) {
      cursor_ = pending_next_;
      wait_ack_ = false;
      retries_ = 0;
      if (finish_after_ack_ && send_done()) {
        finish_after_ack_ = false;
        transfer_on_ = false;
      }
    }
    return;
  }
  if (req.opcode == kOpStart) {
    live_on_ = false;
    release_pending_ = false;
    cursor_ = req.sequence == 0 ? 1u : req.sequence;
    max_records_ = req.max_records;
    sent_ = 0;
    retries_ = 0;
    wait_ack_ = false;
    finish_after_ack_ = false;
    transfer_on_ = true;
  }
}

bool BleScreen::send_done() {
  uint8_t raw[8];
  raw[0] = kBatchDone;
  raw[1] = 0;
  store_u16(raw + 2, sent_);
  store_u32(raw + 4, log_ ? log_->newest() : 0);
  if (!g_stream.notify(raw, sizeof(raw))) {
    if (Serial) Serial.println("sync: done notify failed");
    return false;
  }
  if (Serial) {
    Serial.print("sync: done sent=");
    Serial.println(sent_);
  }
  arm_radio_release();
  return true;
}

void BleScreen::send_next() {
  if (!transfer_on_ || wait_ack_ || !connected() || log_ == nullptr) return;
  if (max_records_ != 0 && sent_ >= max_records_) {
    if (send_done()) transfer_on_ = false;
    return;
  }
  const uint16_t budget = payload_budget();
  uint16_t room = budget > 4 ? static_cast<uint16_t>((budget - 4) / kScreenRecordBytes) : 1;
  if (room == 0) room = 1;
  if (room > 8) room = 8;
  if (max_records_ != 0 && sent_ + room > max_records_) room = static_cast<uint16_t>(max_records_ - sent_);
  ScreenRecord recs[8];
  ReadBatch batch;
  if (!log_->read_from(cursor_, room, recs, &batch)) {
    if (Serial) Serial.println("sync: flash read failed");
    return;
  }
  if (batch.count == 0 && batch.gap) {
    uint8_t raw[20];
    memset(raw, 0, sizeof(raw));
    raw[0] = kBatchGap;
    store_u32(raw + 4, batch.gap_first);
    store_u32(raw + 8, batch.gap_last);
    store_u32(raw + 12, log_->oldest());
    store_u32(raw + 16, log_->newest());
    memcpy(last_packet_, raw, sizeof(raw));
    last_len_ = sizeof(raw);
    if (!g_stream.notify(last_packet_, last_len_)) {
      if (Serial) Serial.println("sync: gap notify failed");
      return;
    }
    ack_expect_ = batch.gap_last;
    pending_next_ = batch.next_sequence;
    finish_after_ack_ = false;
    wait_ack_ = true;
    retries_ = 0;
    ack_deadline_ms_ = millis() + kAckTimeoutMs;
    return;
  }
  if (batch.count == 0) {
    if (send_done()) transfer_on_ = false;
    return;
  }
  const uint16_t len = static_cast<uint16_t>(4 + batch.count * kScreenRecordBytes);
  last_packet_[0] = kBatchData;
  last_packet_[1] = static_cast<uint8_t>(batch.count);
  store_u16(last_packet_ + 2, 0);
  for (uint16_t i = 0; i < batch.count; ++i) {
    pack_screen_record(recs[i], last_packet_ + 4 + i * kScreenRecordBytes);
  }
  last_len_ = len;
  if (!g_stream.notify(last_packet_, last_len_)) {
    if (Serial) Serial.println("sync: notify failed");
    return;
  }
  if (Serial) {
    Serial.print("sync: sent ");
    Serial.println(batch.count);
  }
  sent_ = static_cast<uint16_t>(sent_ + batch.count);
  ack_expect_ = recs[batch.count - 1].sequence;
  pending_next_ = batch.next_sequence;
  finish_after_ack_ = batch.done || (max_records_ != 0 && sent_ >= max_records_);
  wait_ack_ = true;
  retries_ = 0;
  ack_deadline_ms_ = millis() + kAckTimeoutMs;
}

void BleScreen::note_activity() { activity_ms_ = millis(); }

void BleScreen::drop_if_idle() {
  if (!connected() || live_on_ || transfer_on_) return;
  if ((int32_t)(millis() - activity_ms_) < (int32_t)kLinkIdleMs) return;
  if (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) return;
  if (Serial) Serial.println("ble: idle, link dropped");
  disconnect();
}

void BleScreen::poll(uint16_t seconds_to_sample, uint16_t adv_seconds_remaining) {
  if (!ready_) return;
  drop_if_idle();
  build_status(seconds_to_sample, adv_seconds_remaining);
  if (window_on_ && !connected()) apply_advertising();
  if (!transfer_on_) return;
  if (wait_ack_) {
    if ((int32_t)(millis() - ack_deadline_ms_) < 0) return;
    retries_++;
    if (retries_ > kMaxRetries) {
      transfer_on_ = false;
      wait_ack_ = false;
      return;
    }
    g_stream.notify(last_packet_, last_len_);
    ack_deadline_ms_ = millis() + kAckTimeoutMs;
    return;
  }
  send_next();
}
