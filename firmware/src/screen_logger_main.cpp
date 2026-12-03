#include "battery.h"
#include "bme280.h"
#include "clock_rtc.h"
#include "imu_wake.h"
#include "power_mgmt.h"
#include "qspi_flash.h"
#include "codec.h"
#include "screen_ble.h"
#include "screen_codec.h"
#include "screen_log.h"

#include <Arduino.h>
#include <string.h>

static QspiFlash g_flash;
static ScreenLog g_log;
static Bme280 g_bme;
static bool g_storage = false;
static uint64_t g_deadline = 0;
static bool g_window = false;
static uint32_t g_window_end_ms = 0;
static uint64_t g_radio_deadline = 0;
static uint16_t g_radio_minutes = 0;
static uint32_t g_error = kScrErrClockUnset;
static uint32_t g_live_due_ms = 0;
static bool g_live_was = false;

static const uint8_t kBleLedPin = D0;

static void print_centi(int32_t centi) {
  if (centi < 0) {
    Serial.print('-');
    centi = -centi;
  }
  Serial.print(centi / 100);
  Serial.print('.');
  const int32_t frac = centi % 100;
  if (frac < 10) Serial.print('0');
  Serial.print(frac);
}

static uint16_t seconds_until_deadline() {
  const uint64_t now = clock_instance().ticks();
  if (g_deadline <= now) return 0;
  const uint64_t sec = (g_deadline - now) / 32768ull;
  return sec > 65535ull ? 65535u : static_cast<uint16_t>(sec);
}

static uint16_t advertising_seconds_left() {
  if (!g_window) return 0;
  const int32_t left = static_cast<int32_t>(g_window_end_ms - millis());
  if (left <= 0) return 0;
  return static_cast<uint16_t>((left + 999L) / 1000L);
}

static void refresh_ble_led() {
  digitalWrite(LED_RED, HIGH);
  const bool on = g_window || ble_screen().connected();
  digitalWrite(kBleLedPin, on ? HIGH : LOW);
  digitalWrite(LED_BLUE, on ? LOW : HIGH);
}

static void close_window() {
  g_window = false;
  ble_screen().stop_advertising();
  refresh_ble_led();
}

static void close_window_if_due() {
  if (!g_window) return;
  if ((int32_t)(millis() - g_window_end_ms) < 0) return;
  close_window();
}

static uint16_t radio_wakeup_minutes() {
  return g_storage ? g_log.config().radio_wakeup_min : kScreenDefaultRadioWakeupMin;
}

static void arm_radio_deadline() {
  g_radio_minutes = radio_wakeup_minutes();
  g_radio_deadline = clock_instance().ticks() + static_cast<uint64_t>(g_radio_minutes) * 60ull * 32768ull;
}

static void open_window() {
  const uint32_t duration_ms = static_cast<uint32_t>(g_log.config().adv_duration_s) * 1000ul;
  g_window = true;
  g_window_end_ms = millis() + duration_ms;
  ble_screen().start_window();
  refresh_ble_led();
}

static void open_scheduled_window() {
  if (g_window || ble_screen().connected()) return;
  const uint16_t mv = battery_read_mv();
  if (battery_warn(mv)) return;
  open_window();
  if (Serial) Serial.println("radio: scheduled");
}

static uint32_t sample_interval(uint16_t battery_mv) {
  const uint32_t configured = g_storage ? g_log.config().sampling_interval_s : kScreenDefaultIntervalS;
  if (battery_present(battery_mv) && battery_critical(battery_mv)) return kCriticalIntervalS;
  return configured;
}

static void fill_record(ScreenRecord* rec, const BmeReading& reading, BmeStatus sensor, uint16_t mv) {
  memset(rec, 0, sizeof(*rec));
  rec->battery_mV = mv;
  g_error = 0;
  if (clock_instance().valid()) {
    rec->timestamp = clock_instance().now_unix();
    rec->flags |= kScrTimeValid;
  } else {
    rec->timestamp = clock_instance().rtc_seconds();
    g_error |= kScrErrClockUnset;
  }
  if (battery_charging()) rec->flags |= kScrCharging;
  if (!battery_present(mv)) {
    rec->flags |= kScrNoBattery;
  } else if (battery_critical(mv)) {
    rec->flags |= kScrBatteryCritical | kScrBatteryWarning;
    g_error |= kScrErrCriticalBattery | kScrErrLowBattery;
  } else if (battery_warn(mv)) {
    rec->flags |= kScrBatteryWarning;
    g_error |= kScrErrLowBattery;
  }
  if (sensor != kBmeOk) {
    rec->flags |= kScrSensorError | kScrTempInvalid | kScrHumidityInvalid | kScrPressureInvalid;
    g_error |= sensor == kBmeBadId ? kScrErrWrongChip : kScrErrSensorComm;
    return;
  }
  if (!reading.temp_stored || reading.temp_outside) {
    rec->flags |= kScrTempInvalid;
    g_error |= kScrErrSensorRange;
  }
  if (reading.temp_stored) rec->temp_centi = reading.temp_centi;
  if (!reading.humidity_stored) {
    rec->flags |= kScrHumidityInvalid;
    g_error |= kScrErrSensorRange;
  } else {
    rec->humidity_centi = reading.humidity_centi;
  }
  if (!reading.pressure_stored || reading.pressure_outside) {
    rec->flags |= kScrPressureInvalid;
    g_error |= kScrErrSensorRange;
  }
  if (reading.pressure_stored) rec->pressure_pa = reading.pressure_pa;
}

static void take_sample() {
  watchdog_feed();
  const uint16_t timeout = g_storage ? g_log.config().settling_ms : kScreenSettlingDefaultMs;
  BmeReading reading;
  const BmeStatus sensor = g_bme.measure(&reading, timeout);
  watchdog_feed();
  const uint16_t mv = battery_read_mv();
  ScreenRecord rec;
  fill_record(&rec, reading, sensor, mv);
  if (sensor != kBmeOk) {
    if (Serial) Serial.println("fault: sensor");
    led_fault_pulse();
  }
  if (g_storage) {
    if (!g_log.append(rec)) {
      g_error |= kScrErrFlash;
      if (Serial) Serial.println("fault: flash");
      led_fault_pulse();
    }
  } else {
    g_error |= kScrErrFlash;
  }
  ble_screen().note_sample(rec, g_error);
  if (ble_screen().live()) {
    ble_screen().send_live(rec.temp_centi, rec.humidity_centi, rec.pressure_pa, rec.flags);
    g_live_due_ms = millis() + kScreenLivePeriodMs;
  }
  if (battery_warn(mv) && g_window && !ble_screen().connected()) close_window();
  if (Serial) {
    Serial.print("seq=");
    Serial.print(g_storage ? g_log.newest() : 0);
    Serial.print(" temp=");
    print_centi(rec.temp_centi);
    Serial.print(" rh=");
    print_centi(rec.humidity_centi);
    Serial.print(" hPa=");
    print_centi(static_cast<int32_t>(rec.pressure_pa));
    Serial.print(" mV=");
    Serial.print(mv);
    Serial.print(" flags=0x");
    Serial.print(rec.flags, HEX);
    Serial.print(" next=");
    Serial.print(sample_interval(mv));
    Serial.println("s");
  }
}

/* Live readings stay off the flash log. Five seconds is long enough that a
 * forced measurement does not sit on top of the previous one's heat.
 */
static void poll_live() {
  const bool on = ble_screen().live();
  if (g_live_was && !on) g_live_due_ms = 0;
  g_live_was = on;
  if (!on) return;
  const uint32_t now = millis();
  if (g_live_due_ms != 0 && static_cast<int32_t>(now - g_live_due_ms) < 0) return;
  const uint16_t timeout = g_storage ? g_log.config().settling_ms : kScreenSettlingDefaultMs;
  BmeReading reading;
  const BmeStatus sensor = g_bme.measure(&reading, timeout);
  int16_t temp = 0;
  uint16_t hum = 0;
  uint32_t pa = 0;
  uint16_t flags = 0;
  if (sensor != kBmeOk) {
    flags = static_cast<uint16_t>(kScrSensorError | kScrTempInvalid | kScrHumidityInvalid | kScrPressureInvalid);
  } else {
    if (!reading.temp_stored || reading.temp_outside) flags |= kScrTempInvalid;
    if (reading.temp_stored) temp = reading.temp_centi;
    if (!reading.humidity_stored) flags |= kScrHumidityInvalid;
    else hum = reading.humidity_centi;
    if (!reading.pressure_stored || reading.pressure_outside) flags |= kScrPressureInvalid;
    if (reading.pressure_stored) pa = reading.pressure_pa;
  }
  ble_screen().send_live(temp, hum, pa, flags);
  g_live_due_ms = millis() + kScreenLivePeriodMs;
}

static uint32_t g_applied_interval = 0;

static void arm_next_deadline() {
  const uint32_t interval = sample_interval(battery_read_mv());
  g_applied_interval = interval;
  const uint64_t step = static_cast<uint64_t>(interval) * 32768ull;
  const uint64_t now = clock_instance().ticks();
  if (g_deadline == 0) g_deadline = now + step;
  else {
    do {
      g_deadline += step;
    } while (g_deadline <= now);
  }
}

static void apply_interval_change() {
  const uint32_t interval = sample_interval(battery_read_mv());
  if (g_applied_interval == 0 || interval == g_applied_interval) {
    g_applied_interval = interval;
    return;
  }
  g_applied_interval = interval;
  const uint64_t soon = clock_instance().ticks() + static_cast<uint64_t>(interval) * 32768ull;
  if (g_deadline > soon) g_deadline = soon;
}

void setup() {
  power_down_unused();
  pinMode(kBleLedPin, OUTPUT);
  digitalWrite(kBleLedPin, LOW);
  Serial.begin(115200);
  const uint32_t wait_until = millis() + 4000;
  while (!Serial && (int32_t)(millis() - wait_until) < 0) delay(10);
  Serial.println("screen: boot");
  clock_instance().begin();
  battery_begin();
  const bool chip = g_flash.begin();
  g_storage = chip && g_log.mount(g_flash, production_geometry());
  if (!chip) Serial.println("screen: flash chip FAIL");
  else Serial.println(g_storage ? "screen: flash ok" : "screen: flash mount FAIL");
  if (g_storage) {
    g_log.append_event(kScrReboot, clock_instance().rtc_seconds(), false);
    Serial.println("screen: reboot record");
  }
  watchdog_start();
  ble_screen().begin(&g_log, &clock_instance());
  Serial.println("screen: radio ready");
  if (!imu_wake_begin()) Serial.println("IMU wake not detected");
  else Serial.println("screen: imu ok");
  if (!g_bme.begin()) {
    Serial.print("screen: sensor FAIL ");
    Serial.println(bme_status_text(g_bme.last_status()));
  } else {
    Serial.print("screen: bme280 at 0x");
    Serial.println(g_bme.address(), HEX);
  }
  g_deadline = clock_instance().ticks();
  take_sample();
  arm_next_deadline();
  if (!battery_warn(battery_read_mv())) open_window();
  if (g_window) ble_screen().poll(0, 0);
  if (Serial) Serial.println(g_window ? "screen: advertising" : "screen: radio off");
  arm_radio_deadline();
  g_flash.sleep_chip();
}

void loop() {
  watchdog_feed();
  if (imu_wake_take()) {
    const uint16_t mv = battery_read_mv();
    if (battery_warn(mv)) {
      if (g_window && !ble_screen().connected()) close_window();
      if (Serial) Serial.println("shake: battery low, radio stays off");
    } else {
      open_window();
      if (Serial) Serial.println("shake: advertising");
    }
  }
  if (radio_wakeup_minutes() != g_radio_minutes) arm_radio_deadline();
  if (g_radio_deadline != 0 && clock_instance().ticks() >= g_radio_deadline) {
    open_scheduled_window();
    arm_radio_deadline();
  }
  close_window_if_due();
  if (ble_screen().take_erase()) {
    if (g_storage && g_log.clear_records()) {
      ble_screen().set_erase_state(kEraseDone);
      if (Serial) Serial.println("erase: done");
    } else {
      ble_screen().set_erase_state(kEraseFailed);
      if (Serial) Serial.println("erase: failed");
    }
  }
  apply_interval_change();
  if (clock_instance().ticks() >= g_deadline) {
    take_sample();
    arm_next_deadline();
  }
  poll_live();
  ble_screen().poll(seconds_until_deadline(), advertising_seconds_left());
  if (ble_screen().take_radio_release()) {
    close_window();
    ble_screen().disconnect();
    refresh_ble_led();
    if (Serial) Serial.println("sync done: radio off");
  }
  refresh_ble_led();

  uint32_t wait_ms = 1000;
  const uint16_t sec = seconds_until_deadline();
  if (sec == 0) wait_ms = 0;
  else if (sec == 1) wait_ms = 200;
  if (g_window) {
    const int32_t left = static_cast<int32_t>(g_window_end_ms - millis());
    if (left > 0 && static_cast<uint32_t>(left) < wait_ms) wait_ms = static_cast<uint32_t>(left);
  }
  if (ble_screen().connected()) wait_ms = wait_ms > 50 ? 50 : wait_ms;
  if (g_live_due_ms != 0 && ble_screen().live()) {
    const int32_t left = static_cast<int32_t>(g_live_due_ms - millis());
    if (left > 0 && static_cast<uint32_t>(left) < wait_ms) wait_ms = static_cast<uint32_t>(left);
  }
  if (wait_ms > 0) {
    g_flash.sleep_chip();
    delay(wait_ms);
  }
}
