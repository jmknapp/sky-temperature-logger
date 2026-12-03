#include "qspi_flash.h"

#include <Adafruit_SPIFlashBase.h>
#include <Arduino.h>

static Adafruit_FlashTransport_QSPI g_transport;
static Adafruit_SPIFlashBase g_flash(&g_transport);

// The XIAO nRF52840 Sense carries a Puya P25Q16H. That part is defined by
// Adafruit's device table but is not in the library's default probe list.
static const SPIFlash_Device_t kXiaoFlash[] = {P25Q16H};

static const uint8_t kCmdDeepPowerDown = 0xB9;
static const uint8_t kCmdReleasePowerDown = 0xAB;

// The QSPI peripheral reads 00 00 00 while the Puya part is in deep
// power-down, and its command interface does not wake the part. Clock the
// release out on the pins before the peripheral is enabled.
static void release_deep_power_down() {
  pinMode(PIN_QSPI_IO1, INPUT);
  pinMode(PIN_QSPI_IO2, INPUT_PULLUP);
  pinMode(PIN_QSPI_IO3, INPUT_PULLUP);
  pinMode(PIN_QSPI_SCK, OUTPUT);
  pinMode(PIN_QSPI_IO0, OUTPUT);
  pinMode(PIN_QSPI_CS, OUTPUT);
  digitalWrite(PIN_QSPI_SCK, LOW);
  digitalWrite(PIN_QSPI_IO0, HIGH);
  digitalWrite(PIN_QSPI_CS, HIGH);
  delayMicroseconds(2);
  digitalWrite(PIN_QSPI_CS, LOW);
  delayMicroseconds(1);
  uint8_t cmd = kCmdReleasePowerDown;
  for (int bit = 0; bit < 8; ++bit) {
    digitalWrite(PIN_QSPI_IO0, (cmd & 0x80) ? HIGH : LOW);
    delayMicroseconds(1);
    digitalWrite(PIN_QSPI_SCK, HIGH);
    delayMicroseconds(1);
    digitalWrite(PIN_QSPI_SCK, LOW);
    cmd = static_cast<uint8_t>(cmd << 1);
  }
  delayMicroseconds(1);
  digitalWrite(PIN_QSPI_CS, HIGH);
  pinMode(PIN_QSPI_IO0, INPUT);
  pinMode(PIN_QSPI_SCK, INPUT);
  pinMode(PIN_QSPI_CS, INPUT_PULLUP);
  delay(5);
}

// Input buffers on floating QSPI pins draw about a milliamp after the
// peripheral is disabled. CS stays high so the part stays deselected.
// SCK and IO0 are driven low. IO2 and IO3 are the flash WP and HOLD pins
// and are held high so they do not fight the part's pull-ups.
static void park_pins() {
  pinMode(PIN_QSPI_CS, OUTPUT);
  digitalWrite(PIN_QSPI_CS, HIGH);
  pinMode(PIN_QSPI_SCK, OUTPUT);
  digitalWrite(PIN_QSPI_SCK, LOW);
  pinMode(PIN_QSPI_IO0, OUTPUT);
  digitalWrite(PIN_QSPI_IO0, LOW);
  pinMode(PIN_QSPI_IO1, OUTPUT);
  digitalWrite(PIN_QSPI_IO1, LOW);
  pinMode(PIN_QSPI_IO2, OUTPUT);
  digitalWrite(PIN_QSPI_IO2, HIGH);
  pinMode(PIN_QSPI_IO3, OUTPUT);
  digitalWrite(PIN_QSPI_IO3, HIGH);
}

bool QspiFlash::begin() {
  ok_ = false;
  awake_ = true;
  release_deep_power_down();
  if (!g_flash.begin(kXiaoFlash, 1)) {
    uint8_t id[3] = {0, 0, 0};
    g_transport.readCommand(0x9F, id, 3);
    Serial.print("logger: jedec ");
    Serial.print(id[0], HEX);
    Serial.print(' ');
    Serial.print(id[1], HEX);
    Serial.print(' ');
    Serial.println(id[2], HEX);
    g_transport.end();
    awake_ = false;
    park_pins();
    return false;
  }
  size_ = g_flash.size();
  sector_ = SFLASH_SECTOR_SIZE;
  ok_ = size_ >= (2u * 1024u * 1024u) && sector_ == 4096u;
  return ok_;
}

uint32_t QspiFlash::size() const { return size_; }
uint32_t QspiFlash::sector_size() const { return sector_; }

void QspiFlash::wake_chip() {
  if (!ok_ || awake_) return;
  // The QSPI command interface cannot wake this part. The peripheral is
  // already off. Clock the release on the pins, then hand them back.
  release_deep_power_down();
  g_transport.begin();
  awake_ = true;
}

void QspiFlash::sleep_chip() {
  if (!awake_) return;
  if (ok_) {
    g_transport.runCommand(kCmdDeepPowerDown);
    delayMicroseconds(30);
  }
  g_transport.end();
  park_pins();
  awake_ = false;
}

bool QspiFlash::read(uint32_t addr, uint8_t* dst, size_t len) {
  if (!ok_ || dst == nullptr) return false;
  wake_chip();
  return g_flash.readBuffer(addr, dst, static_cast<uint32_t>(len)) == len;
}

bool QspiFlash::program(uint32_t addr, const uint8_t* src, size_t len) {
  if (!ok_ || src == nullptr) return false;
  wake_chip();
  return g_flash.writeBuffer(addr, src, static_cast<uint32_t>(len)) == len;
}

bool QspiFlash::erase(uint32_t addr) {
  if (!ok_ || sector_ == 0 || (addr % sector_) != 0) return false;
  wake_chip();
  return g_flash.eraseSector(addr / sector_);
}
