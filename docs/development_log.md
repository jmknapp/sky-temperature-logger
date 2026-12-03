# Development log

Dates below are 23 November 2026. Times are UTC from the build tools. Nothing in this log is a hardware pass.

## What was built

Firmware for the Seeed XIAO nRF52840 Sense on PlatformIO, using the Seeed nRF52 Arduino core (Adafruit Bluefruit, SoftDevice S140), not mbed or Zephyr.

- `phase1` reads the MLX90614 over I2C at 100 kHz and prints object and ambient temperature. It does not enable the battery divider and it does not sleep the sensor.
- `logger` is the unattended image: RTC2 deadlines, sensor sleep, QSPI ring, BLE advertising window, watchdog.
- Host tests in `firmware/test/host_main.cpp` cover PEC, temperature conversion, wrap, torn writes, and CRC gaps. They were not executed on this PC.
- `android/SkyMonitor` is a foreground Kotlin app: scan, manual sync, Room store keyed by device id and sequence, chart, CSV. It compiled in Android Studio Rabbit 2 on 23 November 2026 after the Gradle wrapper moved to 8.13 and the Android Gradle Plugin to 8.13.2. It has not been installed on the phone or exercised against a logger.

## Toolchain on this PC

- Python 3.12.10, user install.
- PlatformIO 6.2.0 (`python -m platformio`).
- Git 2.56.1. PlatformIO refused to fetch the board platform until Git was installed. The first `pio run` failed with "Please install Git client".
- Platform pin `Seeed-Studio/platform-seeedboards` commit `a6fd41debbbcda13b5340fff50c9092ed3289194` (SeeedStudio 1.1.1).
- Toolchain `toolchain-gccarmnoneeabi` 1.70201.0. Application Control did not block it.
- LLVM MinGW clang 23 is installed and is blocked. Loading `libLLVM-23.dll` returns WinError 4551. `tools/run_host_tests.ps1` exited `0xC0E90002` with no compiler output. The host tests have not passed.

## Compiles that did finish

Phase 1, 23:02:43Z, 50.5 s:

- RAM 7528 bytes of 237568 (3.2%)
- Flash 47068 bytes of 811008 (5.8%)

Logger, 23:05:23Z, after the QSPI fix below:

- RAM 25392 bytes of 237568 (10.7%)
- Flash 137224 bytes of 811008 (16.9%)

The images were not uploaded. No board was attached for these commands.

## API corrections found from the real headers

- `Adafruit_SPIFlash` in 4.3.4 has no `sectorSize()` and no `runCommand()`. The logger uses `Adafruit_SPIFlashBase`, sector size `SFLASH_SECTOR_SIZE` (4096), and deep power-down commands on the QSPI transport (`0xB9` / `0xAB`). The library's default probe list does not include the XIAO's Puya P25Q16H, so `begin()` is given that device entry. JEDEC id in the table is manufacturer `0x85`, type `0x60`, capacity `0x15`.
- Characteristic permissions are `SecureMode_t` (`SECMODE_ENC_NO_MITM`), not `ble_gap_conn_sec_mode_t`.
- The connection method is `requestMtuExchange(247)`, not `requestMtu()`.
- `Wire.setTimeout` exists because `TwoWire` inherits `Stream`, and it does not bound an I2C transaction. The sensor driver does not call it. SMBus transactions stay short so the MLX90614's own SCL-low timeout (about 27 ms) is not tripped.

## What still requires the hardware

1. Confirm the can marking is ESF-DCI, and inspect the breakout for a regulator, pull-ups, and a decoupling capacitor before treating the wiring note as final.
2. Flash `phase1` over USB with no battery. Check that SDA and SCL idle near 3.3 V. Read object and ambient, including a hand versus open sky.
3. Meter the cell and confirm BAT+ / BAT− before connecting it. Do not assume connector polarity.
4. Flash `logger`. Confirm a reboot record, then current in sleep, during a sample, and while advertising, with USB unplugged.
5. Compare the ADC millivolts with a meter. The scale is the schematic ratio, not a calibration.
6. Pair a Pixel 9, set the clock, sync, and open the CSV. Android Studio has to generate the Gradle wrapper; the wrapper jar is not in the tree.
7. Leak-test a drilled dummy box, then a 7- to 14-day outdoor run. The clear lid is not an infrared window.

Retention at the default 300 s interval is about 169 days (384 sectors × 127 records), not the 341 days in the illustrated power example. That example's current (`8 mA × 2 s + 3 mA × 30 s + 20 µA × 268 s`) is an illustration, not a measurement from this board.
