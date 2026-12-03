# Development

Windows and Linux use the same PlatformIO project. The host tests are ordinary C++17 and do not need the ARM toolchain.

## Firmware

Install PlatformIO (`pip install platformio`) and Git. A user-level pip install puts `pio` in `%APPDATA%\Python\Python312\Scripts`. Add that folder to your user PATH, or call `python -m platformio` with the Python that has PlatformIO. From `firmware/`:

```text
pio run -e phase1
pio run -e phase1 -t upload
pio device monitor -b 115200
```

The logger image is `pio run -e logger`. It enables the watchdog. If an upload is refused because the application is running, double-tap the reset button to enter the UF2 bootloader and try again. The board USB IDs are 2886:8045 and 2886:0045.

Phase 1 is the only image to flash until the sensor printout looks right. The logger image expects the external flash and will run without a battery, but it is the unattended program: it sleeps the sensor, writes the circular log, and brings the radio up for 30 seconds only after a shake.

On Linux, add a udev rule for those USB IDs if upload cannot open the port. The PlatformIO udev rules package covers the Seeed bootloader.

The Stevenson screen image is a different program on the same board. `pio run -e screen1` is the USB BME280 test. `pio run -e screen` is the unattended logger. Details are in [../screen/README.md](../screen/README.md).

Pinned pieces:

- Platform `Seeed-Studio/platform-seeedboards` at commit `a6fd41debbbcda13b5340fff50c9092ed3289194`
- Board `seeed-xiao-afruitnrf52-nrf52840-sense`
- `Adafruit SPIFlash` 4.3.4 on the logger environment only

`lib_archive = no` and `fix_link.py` are there because this PlatformIO port does not link TinyUSB and the nRF crypto archive correctly without them.

## Host tests

The ring buffer, PEC vectors, and temperature conversion compile without the board:

```text
clang++ -std=c++17 -Wall -Wextra -I firmware/include -I firmware/sim -o sky_tests firmware/test/host_main.cpp firmware/src/codec.cpp firmware/src/ring_log.cpp
./sky_tests
```

`tools/run_host_tests.ps1` is the same command for the LLVM MinGW layout used on this machine. A corporate application-control policy may refuse that compiler. The tests are still the acceptance check for the log; run them on a machine that allows the compiler.

## Android

Open `android/SkyMonitor` in Android Studio for the sky logger, or `android/ScreenMonitor` for the Stevenson-screen logger. Compile SDK 35, minimum 31, Kotlin 2.0, Jetpack Compose, Room, MPAndroidChart. Studio will create the Gradle wrapper if the jar is not in the tree. No internet permission is requested. Each app talks only to its own logger over BLE and writes CSV through the system file picker. Screen Monitor looks for service `8a6f0101-…` and the name ScreenLog.

There is no cloud account and no background sync. Shake the logger, open Discover, connect, then use Sync. A finished sync turns the radio off on battery. Connect without syncing to read the latest sample, open Go LIVE for a five-minute trace, set the clock, or write settings.
