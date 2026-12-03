#include "battery.h"
#include "qspi_flash.h"

#include <Arduino.h>
#include <PDM.h>

#include <math.h>

namespace {

constexpr uint8_t kWhoAmI = 0x6A;

bool g_imu_id_ok = false;
bool g_imu_gravity_ok = false;
bool g_flash_ok = false;
bool g_mic_ok = false;
uint32_t g_flash_bytes = 0;
uint16_t g_battery_mv = 0;
uint32_t g_mic_samples = 0;
int16_t g_mic_peak = 0;
int g_ax_mg = 0;
int g_ay_mg = 0;
int g_az_mg = 0;
int g_mag_mg = 0;

volatile uint32_t g_pdm_samples = 0;
volatile int16_t g_pdm_peak = 0;

int raw_to_mg(int16_t raw) { return (static_cast<int32_t>(raw) * 61) / 1000; }

void on_pdm() {
  int16_t buf[256];
  int nbytes = PDM.available();
  if (nbytes <= 0) return;
  if (nbytes > static_cast<int>(sizeof(buf))) nbytes = static_cast<int>(sizeof(buf));
  PDM.read(buf, nbytes);
  const int count = nbytes / 2;
  int16_t peak = g_pdm_peak;
  for (int i = 0; i < count; ++i) {
    int16_t v = buf[i];
    if (v < 0) v = static_cast<int16_t>(-v);
    if (v > peak) peak = v;
  }
  g_pdm_peak = peak;
  g_pdm_samples += static_cast<uint32_t>(count);
}

void led_pulse(uint8_t pin) {
  digitalWrite(pin, LOW);
  delay(120);
  digitalWrite(pin, HIGH);
}

void print_report() {
  Serial.println("sky sense check");
  Serial.println("board Seeed XIAO nRF52840 Sense");
  Serial.println("MLX90614 left unwired");
  Serial.print("imu whoami ");
  Serial.println(g_imu_id_ok ? "ok" : "FAIL");
  Serial.print("accel_mg x=");
  Serial.print(g_ax_mg);
  Serial.print(" y=");
  Serial.print(g_ay_mg);
  Serial.print(" z=");
  Serial.print(g_az_mg);
  Serial.print(" mag=");
  Serial.print(g_mag_mg);
  Serial.println(g_imu_gravity_ok ? " ok" : " FAIL");
  Serial.print("flash_bytes=");
  Serial.print(g_flash_bytes);
  Serial.println(g_flash_ok ? " ok" : " FAIL");
  Serial.print("battery_mV=");
  Serial.print(g_battery_mv);
  Serial.println(battery_present(g_battery_mv) ? " cell" : " no-cell");
  Serial.print("mic_samples=");
  Serial.print(g_mic_samples);
  Serial.print(" peak=");
  Serial.print(g_mic_peak);
  Serial.println(g_mic_ok ? " ok" : " FAIL");
  const bool pass = g_imu_id_ok && g_imu_gravity_ok && g_flash_ok && g_mic_ok;
  Serial.println(pass ? "result PASS" : "result FAIL");
}

}  // namespace

static void bus_high(uint8_t pin) { pinMode(pin, INPUT_PULLUP); }

static void bus_low(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}

static bool wait_high(uint8_t pin) {
  bus_high(pin);
  for (int i = 0; i < 200; ++i) {
    if (digitalRead(pin)) return true;
    delayMicroseconds(5);
  }
  return false;
}

static bool bb_start() {
  bus_high(PIN_WIRE1_SDA);
  if (!wait_high(PIN_WIRE1_SCL)) return false;
  delayMicroseconds(5);
  bus_low(PIN_WIRE1_SDA);
  delayMicroseconds(5);
  bus_low(PIN_WIRE1_SCL);
  return true;
}

static void bb_stop() {
  bus_low(PIN_WIRE1_SDA);
  wait_high(PIN_WIRE1_SCL);
  delayMicroseconds(5);
  bus_high(PIN_WIRE1_SDA);
}

static bool bb_write(uint8_t value) {
  for (int i = 0; i < 8; ++i) {
    if (value & 0x80) bus_high(PIN_WIRE1_SDA);
    else bus_low(PIN_WIRE1_SDA);
    value = static_cast<uint8_t>(value << 1);
    delayMicroseconds(2);
    if (!wait_high(PIN_WIRE1_SCL)) return false;
    delayMicroseconds(4);
    bus_low(PIN_WIRE1_SCL);
  }
  bus_high(PIN_WIRE1_SDA);
  delayMicroseconds(2);
  if (!wait_high(PIN_WIRE1_SCL)) return false;
  const bool ack = digitalRead(PIN_WIRE1_SDA) == LOW;
  delayMicroseconds(4);
  bus_low(PIN_WIRE1_SCL);
  return ack;
}

static bool bb_read_byte(uint8_t* value, bool ack) {
  uint8_t out = 0;
  bus_high(PIN_WIRE1_SDA);
  for (int i = 0; i < 8; ++i) {
    out = static_cast<uint8_t>(out << 1);
    if (!wait_high(PIN_WIRE1_SCL)) return false;
    if (digitalRead(PIN_WIRE1_SDA)) out |= 1;
    delayMicroseconds(4);
    bus_low(PIN_WIRE1_SCL);
  }
  if (ack) bus_low(PIN_WIRE1_SDA);
  else bus_high(PIN_WIRE1_SDA);
  delayMicroseconds(2);
  if (!wait_high(PIN_WIRE1_SCL)) return false;
  delayMicroseconds(4);
  bus_low(PIN_WIRE1_SCL);
  *value = out;
  return true;
}

void run_tests() {
  Serial.println("sense: pwr");
  Serial.flush();
  // SDA/SCL pull-ups are tied to P1.08, which is also the IMU supply.
  // Leave the bus floating until that pin is sourcing, or the lines are held low.
  pinMode(PIN_WIRE1_SDA, INPUT);
  pinMode(PIN_WIRE1_SCL, INPUT);
  digitalWrite(PIN_LSM6DS3TR_C_POWER, HIGH);
  pinMode(PIN_LSM6DS3TR_C_POWER, OUTPUT_S0H1);
  delay(20);

  auto bus_up = [](const char* tag) {
    const bool scl_up = wait_high(PIN_WIRE1_SCL);
    const bool sda_up = wait_high(PIN_WIRE1_SDA);
    Serial.print("sense: bus ");
    Serial.print(tag);
    Serial.print(" scl=");
    Serial.print(scl_up ? "high" : "LOW");
    Serial.print(" sda=");
    Serial.println(sda_up ? "high" : "LOW");
    Serial.flush();
    return scl_up && sda_up;
  };
  const bool lines_up = bus_up("s0h1");

  uint8_t who = 0;
  const bool who_read = lines_up && bb_start() && bb_write(0xD4) && bb_write(0x0F) &&
                        bb_start() && bb_write(0xD5) && bb_read_byte(&who, false);
  bb_stop();
  g_imu_id_ok = who_read && who == kWhoAmI;
  Serial.print("sense: who=0x");
  Serial.println(who, HEX);
  if (g_imu_id_ok) {
    bb_start();
    bb_write(0xD4);
    bb_write(0x12);
    bb_write(0x01);
    bb_stop();
    delay(20);
    bb_start();
    bb_write(0xD4);
    bb_write(0x10);
    bb_write(0x40);
    bb_stop();
    delay(30);
    uint8_t raw[6] = {};
    bool got = bb_start() && bb_write(0xD4) && bb_write(0x28) && bb_start() && bb_write(0xD5);
    for (int i = 0; got && i < 6; ++i) got = bb_read_byte(&raw[i], i < 5);
    bb_stop();
    if (got) {
      const int16_t x = static_cast<int16_t>(raw[0] | (raw[1] << 8));
      const int16_t y = static_cast<int16_t>(raw[2] | (raw[3] << 8));
      const int16_t z = static_cast<int16_t>(raw[4] | (raw[5] << 8));
      g_ax_mg = raw_to_mg(x);
      g_ay_mg = raw_to_mg(y);
      g_az_mg = raw_to_mg(z);
      const float mag = sqrtf(static_cast<float>(g_ax_mg) * g_ax_mg +
                              static_cast<float>(g_ay_mg) * g_ay_mg +
                              static_cast<float>(g_az_mg) * g_az_mg);
      g_mag_mg = static_cast<int>(mag + 0.5f);
      g_imu_gravity_ok = g_mag_mg > 700 && g_mag_mg < 1400;
    }
  }

  Serial.println("sense: imu done");

  QspiFlash flash;
  Serial.println("sense: flash begin");
  g_flash_ok = flash.begin();
  g_flash_bytes = g_flash_ok ? flash.size() : 0;
  Serial.println("sense: flash done");

  battery_begin();
  g_battery_mv = battery_read_mv();
  Serial.println("sense: battery done");

  PDM.onReceive(on_pdm);
  Serial.println("sense: mic begin");
  if (PDM.begin(1, 16000)) {
    delay(400);
    g_mic_samples = g_pdm_samples;
    g_mic_peak = g_pdm_peak;
    g_mic_ok = g_mic_samples > 100 && g_mic_peak > 0;
  }
  PDM.end();
  Serial.println("sense: mic done");

  print_report();
  led_pulse((g_imu_id_ok && g_imu_gravity_ok && g_flash_ok && g_mic_ok) ? LED_BLUE : LED_RED);
}

void setup() {
  pinMode(LED_RED, OUTPUT);
  pinMode(LED_GREEN, OUTPUT);
  pinMode(LED_BLUE, OUTPUT);
  digitalWrite(LED_RED, HIGH);
  digitalWrite(LED_GREEN, HIGH);
  digitalWrite(LED_BLUE, HIGH);
  Serial.begin(115200);
  led_pulse(LED_BLUE);
}

void loop() {
  static uint8_t stage = 0;
  if (!Serial) {
    delay(20);
    return;
  }
  if (stage == 0) {
    Serial.println("sense: start");
    stage = 1;
    return;
  }
  if (stage == 1) {
    run_tests();
    stage = 2;
  }
  print_report();
  led_pulse(LED_BLUE);
  delay(2000);
}
