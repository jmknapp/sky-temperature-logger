#include "battery.h"
#include "ble_sky.h"
#include "clock_rtc.h"
#include "imu_wake.h"
#include "mlx90614.h"
#include "power_mgmt.h"
#include "qspi_flash.h"

#include <Arduino.h>

static QspiFlash g_flash;
static RingLog g_log;
static Mlx90614 g_mlx;
static bool g_storage = false;
static uint64_t g_deadline = 0;
static bool g_window = false;
static uint32_t g_window_end_ms = 0;
static uint64_t g_radio_deadline = 0;
static uint16_t g_radio_minutes = 0;
static uint32_t g_error = kErrClockUnset;
static bool g_have_sky = false;
static int16_t g_sky_centi = 0;
static uint32_t g_interval_s = 0;
static uint32_t g_rough_until_s = 0;
static bool g_fast_interval = false;
static const uint32_t kLivePeriodMs = 1000;
static uint32_t g_live_due_ms = 0;
static bool g_live_was = false;

static void note_sky(int16_t sky, bool sky_ok, uint16_t battery_mv, uint32_t now_s);

/* Radio indicator. The onboard blue LED is active low and shows through
 * the clear lid. D0 stays active high so an external LED can be added
 * later: anode through 2.2 kΩ, cathode to GND.
 */
static const uint8_t kBleLedPin = D0;

static void print_centi(int16_t centi) {
  int value = centi;
  if (value < 0) {
    Serial.print("-");
    value = -value;
  }
  Serial.print(value / 100);
  Serial.print(".");
  const int frac = value % 100;
  if (frac < 10) Serial.print("0");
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
  // The core's internal-flash cache (used for saving pairing keys) lights
  // LED_BUILTIN assuming active high. On this board red is active low, so
  // the write leaves red on.
  digitalWrite(LED_RED, HIGH);
  const bool on = g_window || ble_instance().connected();
  digitalWrite(kBleLedPin, on ? HIGH : LOW);
  digitalWrite(LED_BLUE, on ? LOW : HIGH);
}

static void close_window() {
  g_window = false;
  ble_instance().stop_advertising();
  refresh_ble_led();
}

static void close_window_if_due() {
  if (!g_window) return;
  if ((int32_t)(millis() - g_window_end_ms) < 0) return;
  close_window();
}

static uint16_t radio_wakeup_minutes() {
  return g_storage ? g_log.config().radio_wakeup_min : kDefaultRadioWakeupMin;
}

static void arm_radio_deadline() {
  g_radio_minutes = radio_wakeup_minutes();
  g_radio_deadline = clock_instance().ticks() + static_cast<uint64_t>(g_radio_minutes) * 60ull * 32768ull;
}

static void open_window() {
  const uint32_t duration_ms = static_cast<uint32_t>(g_log.config().adv_duration_s) * 1000ul;
  g_window = true;
  g_window_end_ms = millis() + duration_ms;
  ble_instance().start_window();
  refresh_ble_led();
}

static void open_scheduled_window() {
  if (g_window || ble_instance().connected()) return;
  const uint16_t mv = battery_read_mv();
  if (battery_warn(mv)) return;
  open_window();
  if (Serial) Serial.println("radio: scheduled");
}

static void take_sample() {
  watchdog_feed();
  const uint16_t settling = g_storage ? g_log.config().settling_ms : kDefaultSettlingMs;
  if (g_mlx.sleeping()) g_mlx.wake();
  delay(settling);
  watchdog_feed();

  TempRead object;
  TempRead ambient;
  const MlxStatus sensor = g_mlx.read_temperatures(&object, &ambient);
  if (!ble_instance().live()) g_mlx.sleep();
  const uint16_t mv = battery_read_mv();

  SkyRecord rec;
  memset(&rec, 0, sizeof(rec));
  rec.battery_mV = mv;
  g_error = 0;
  if (clock_instance().valid()) {
    rec.timestamp = clock_instance().now_unix();
    rec.flags |= kFlagTimeValid;
  } else {
    rec.timestamp = clock_instance().rtc_seconds();
    g_error |= kErrClockUnset;
  }

  if (battery_charging()) rec.flags |= kFlagCharging;
  if (!battery_present(mv)) {
    rec.flags |= kFlagNoBattery;
  } else if (battery_critical(mv)) {
    rec.flags |= kFlagBatteryCritical | kFlagBatteryWarning;
    g_error |= kErrCriticalBattery | kErrLowBattery;
  } else if (battery_warn(mv)) {
    rec.flags |= kFlagBatteryWarning;
    g_error |= kErrLowBattery;
  }

  if (g_fast_interval) rec.flags |= kFlagFastSample;

  if (sensor != kMlxOk) {
    rec.flags |= kFlagSensorError | kFlagSkyInvalid | kFlagAmbientInvalid;
    g_error |= sensor == kMlxPecFail ? kErrPec : kErrSensorComm;
    if (Serial) Serial.println("fault: sensor");
    led_fault_pulse();
  } else {
    if (!object.stored || object.outside_spec) {
      rec.flags |= kFlagSkyInvalid;
      g_error |= kErrSensorRange;
    }
    if (object.stored) rec.sky_temp_centiC = object.centi_c;
    if (!ambient.stored || ambient.outside_spec) {
      rec.flags |= kFlagAmbientInvalid;
      g_error |= kErrSensorRange;
    }
    if (ambient.stored) rec.ambient_temp_centiC = ambient.centi_c;
  }
  note_sky(object.centi_c, sensor == kMlxOk && object.stored, mv, rec.timestamp);

  if (g_storage) {
    if (!g_log.append(rec)) {
      g_error |= kErrFlash;
      if (Serial) Serial.println("fault: flash");
      led_fault_pulse();
    }
  } else {
    g_error |= kErrFlash;
  }

  ble_instance().note_sample(rec, g_error);
  if (ble_instance().live()) {
    ble_instance().send_live(rec.sky_temp_centiC, rec.ambient_temp_centiC, static_cast<uint8_t>(rec.flags));
    g_live_due_ms = millis() + kLivePeriodMs;
  }
  if (battery_warn(mv) && g_window && !ble_instance().connected()) close_window();

  if (Serial) {
    Serial.print("seq=");
    Serial.print(g_storage ? g_log.newest() : 0);
    Serial.print(" sky=");
    print_centi(rec.sky_temp_centiC);
    Serial.print(" amb=");
    print_centi(rec.ambient_temp_centiC);
    Serial.print(" mV=");
    Serial.print(mv);
    Serial.print(" flags=0x");
    Serial.print(rec.flags, HEX);
    Serial.print(" next=");
    Serial.print(g_interval_s);
    Serial.println("s");
  }
}

static void note_sky(int16_t sky, bool sky_ok, uint16_t battery_mv, uint32_t now_s) {
  const uint32_t configured = g_storage ? g_log.config().sampling_interval_s : kDefaultIntervalS;
  const uint32_t elapsed = g_interval_s == 0 ? configured : g_interval_s;
  int32_t delta = 0;
  const bool have = sky_ok && g_have_sky;
  if (have) {
    delta = static_cast<int32_t>(sky) - static_cast<int32_t>(g_sky_centi);
    if (delta < 0) delta = -delta;
  }
  const bool critical = battery_present(battery_mv) && battery_critical(battery_mv);
  if (have && adaptive_rate_is_rough(elapsed, delta)) {
    g_rough_until_s = now_s > 0xFFFFFFFFu - kAdaptiveMemoryS ? 0xFFFFFFFFu : now_s + kAdaptiveMemoryS;
  }
  uint32_t interval = adaptive_sample_interval(configured, elapsed, sky_ok ? delta : 0,
                                               sky_ok ? have : g_interval_s != 0, critical);
  interval = adaptive_hold_rough(interval, now_s, g_rough_until_s, critical);
  g_interval_s = interval;
  g_fast_interval = !critical && g_interval_s < configured;
  if (sky_ok) {
    g_sky_centi = sky;
    g_have_sky = true;
  }
}

/* Live readings stay off the flash log. The bus is idle for about a second
 * between reads, so SCL is not running while the thermopile integrates.
 */
static void poll_live() {
  const bool on = ble_instance().live();
  if (g_live_was && !on) {
    g_live_due_ms = 0;
    if (!g_mlx.sleeping()) g_mlx.sleep();
  }
  g_live_was = on;
  if (!on) return;
  const uint32_t now = millis();
  if (g_live_due_ms != 0 && static_cast<int32_t>(now - g_live_due_ms) < 0) return;

  if (g_mlx.sleeping()) {
    g_mlx.wake();
    const uint16_t settling = g_storage ? g_log.config().settling_ms : kDefaultSettlingMs;
  delay(settling);
  watchdog_feed();
  }

  TempRead object = {};
  TempRead ambient = {};
  const MlxStatus sensor = g_mlx.read_temperatures(&object, &ambient);
  int16_t sky = 0;
  int16_t amb = 0;
  uint8_t flags = 0;
  if (sensor != kMlxOk) {
    flags = static_cast<uint8_t>(kFlagSensorError | kFlagSkyInvalid | kFlagAmbientInvalid);
  } else {
    if (!object.stored || object.outside_spec) flags |= static_cast<uint8_t>(kFlagSkyInvalid);
    if (object.stored) sky = object.centi_c;
    if (!ambient.stored || ambient.outside_spec) flags |= static_cast<uint8_t>(kFlagAmbientInvalid);
    if (ambient.stored) amb = ambient.centi_c;
  }
  ble_instance().send_live(sky, amb, flags);
  g_live_due_ms = millis() + kLivePeriodMs;
}

static void arm_next_deadline() {
  const uint32_t configured = g_storage ? g_log.config().sampling_interval_s : kDefaultIntervalS;
  const uint32_t interval = g_interval_s == 0 ? configured : g_interval_s;
  const uint64_t step = static_cast<uint64_t>(interval) * 32768ull;
  const uint64_t now = clock_instance().ticks();
  if (g_deadline == 0) g_deadline = now + step;
  else {
    do {
      g_deadline += step;
    } while (g_deadline <= now);
  }
}

void setup() {
  power_down_unused();
  pinMode(kBleLedPin, OUTPUT);
  digitalWrite(kBleLedPin, LOW);
  Serial.begin(115200);
  const uint32_t wait_until = millis() + 4000;
  while (!Serial && (int32_t)(millis() - wait_until) < 0) delay(10);
  Serial.println("logger: boot");
  clock_instance().begin();
  battery_begin();
  const bool chip = g_flash.begin();
  g_storage = chip && g_log.mount(g_flash, production_geometry());
  if (!chip) Serial.println("logger: flash chip FAIL");
  else Serial.println(g_storage ? "logger: flash ok" : "logger: flash mount FAIL");
  if (g_storage) {
    g_log.append_event(kFlagReboot, clock_instance().rtc_seconds(), false);
    Serial.println("logger: reboot record");
  }
  watchdog_start();
  ble_instance().begin(&g_log, &clock_instance());
  Serial.println("logger: radio ready");
  if (!imu_wake_begin()) Serial.println("IMU wake not detected");
  else Serial.println("logger: imu ok");
  Serial.println("logger: sensor");
  g_mlx.begin();
  g_deadline = clock_instance().ticks();
  take_sample();
  arm_next_deadline();
  if (!battery_warn(battery_read_mv())) open_window();
  if (g_window) ble_instance().poll(0, 0);
  arm_radio_deadline();
  g_flash.sleep_chip();
}

void loop() {
  watchdog_feed();
  if (imu_wake_take()) {
    const uint16_t mv = battery_read_mv();
    if (battery_warn(mv)) {
      if (g_window && !ble_instance().connected()) close_window();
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
  if (ble_instance().take_erase()) {
    if (g_storage && g_log.clear_records()) {
      ble_instance().set_erase_state(kEraseDone);
      if (Serial) Serial.println("erase: done");
    } else {
      ble_instance().set_erase_state(kEraseFailed);
      if (Serial) Serial.println("erase: failed");
    }
  }
  if (clock_instance().ticks() >= g_deadline) {
    take_sample();
    arm_next_deadline();
  }
  poll_live();
  ble_instance().poll(seconds_until_deadline(), advertising_seconds_left());
  if (ble_instance().take_radio_release()) {
    close_window();
    ble_instance().disconnect();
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
  if (ble_instance().connected()) wait_ms = wait_ms > 50 ? 50 : wait_ms;
  if (wait_ms > 0) {
    g_flash.sleep_chip();
    delay(wait_ms);
  }
}
