# Architecture and hardware compatibility

Status: design and source, not a tested instrument. The illustrated baseline (23 November 2026) is the product specification. Manufacturer documents below were checked while writing this tree. Seller listings were not treated as electrical specifications.

## What the instrument does

Every 300 seconds the XIAO wakes from System ON sleep, lets the MLX90614 settle, reads object (sky) and die temperature, reads battery voltage, and appends one record. The radio stays off. A shake above about 0.25 g on the onboard accelerometer opens the 30-second advertising window, and another shake restarts that window. A connected phone can overlap it. When a sync finishes, the logger waits half a second for the done packet to leave, then drops the link and stops advertising. A connection that never starts a sync stays up, which is how the Now tab shows the latest stored sample. Go LIVE asks for a reading about once a second and draws the last five minutes. Those readings are notified and not written to flash. STOP ends the run. The onboard blue LED, and D0, are lit while advertising or connected. The next deadline is an absolute RTC2 tick, so a long connection does not skip the sample and a late sample does not pile up a backlog.

The first sample after boot is immediate so a bench reset is visible. Later samples stay on that boot's tick grid. Until the phone sets the clock, a record stores RTC2 seconds since that boot and leaves the time-valid flag clear. A clock-sync record stores the phone's UTC, that RTC second, and, when a clock was already set, how many seconds the logger disagreed by. The phone places the earlier rows from those seconds and stretches timestamps between two syncs. Flash is left as written. Reset and power loss start a new RTC2 count.

## Framework

Seeed's nRF52 Arduino core, which is the Adafruit Bluefruit / FreeRTOS / S140 stack, via PlatformIO:

- platform `Seeed-Studio/platform-seeedboards` commit `a6fd41debbbcda13b5340fff50c9092ed3289194` (release 1.1.1)
- board `seeed-xiao-afruitnrf52-nrf52840-sense`
- `lib_archive = no`, plus `fix_link.py`, because this platform drops the nRFCrypto link path and mis-archives TinyUSB otherwise

That combination is the one Seeed documents for BLE on this board. The mbed core for the same module does not provide Bluefruit. Zephyr would be a stronger low-power story and a clearer flash map, and it would also be a different BLE API, a different sleep model, and a different board port. The baseline asks for an Arduino/Bluefruit starting point once BLE, QSPI, RTC wake, System ON sleep, and I2C are available. They are available here, with the sleep path being FreeRTOS idle plus `sd_app_evt_wait` inside `delay()`, not a bare-metal WFI loop. That is the tradeoff.

SoftDevice S140 owns RTC0. This firmware uses RTC2 at 32768 Hz, the board's LFXO (`USE_LFXO` in the Seeed variant). RTC2 stops on reset and when VDD collapses. It is not a battery-backed wall clock.

## Sensor

Checked against the Melexis MLX90614 datasheet (the copy examined was the revision mirrored as 3901090614) and the Melexis FIR selection guide V9/01-2025.

| Item | Result |
| --- | --- |
| MLX90614ESF-DCI | 3 V medical, gradient compensated, single zone, 5° FOV, TO-39, barrel about 20.2 mm tall and 9.1 mm across |
| Supply | 2.6 V to 3.6 V operating. Absolute maximum on the 3 V family is 5 V. Sleep current 2.5 µA typical, 6 µA max over temperature |
| Not a 5 V part | The `D` option is the 3 V medical grade. Do not power the die from 5 V |
| SMBus address | Factory default 0x5A. RAM Ta is 0x06, Tobj1 is 0x07. The value is 0.02 K per count: centi-degrees = raw × 2 − 27315 |
| Example check | Raw 0x3AD2 is 28.01 °C. Raw 0x27AD is −70.01 °C. Sleep command for address 0x5A is command 0xFF with PEC 0xE8 |
| Wake | SCL high, then SDA held low for at least 33 ms. First result is valid after 0.25 s typical. The on-chip IIR is skipped for that first result |
| Narrow FOV | The datasheet warns that SCL routed inside the can couples into the thermopile, especially on a narrow field. Continuous reads are the wrong pattern. This logger is quiet for the settle time, then reads object and ambient once |
| Optics | xCH and xCI use an uncoated silicon lens. They are the exception to the 5.5–14 µm coated filter on the other variants. Silicon also passes near-infrared, so sun in the 5° beam will dominate a sky reading |
| Accuracy | Medical ±0.2 °C applies near body temperature under isothermal conditions. It is not the accuracy of a cold sky. The headline object span is about −70 °C to +380 °C |

int16 hundredths cannot hold +382 °C. A raw value that does not fit is stored as 0 with the invalid flag set. It is not clamped to 327.67 °C. A value inside int16 but outside the datasheet span is stored as measured and flagged.

The Adafruit MLX90614 library speaks the same SMBus map, so it can read a DCI, but it does not implement the sleep command or the PEC check this project needs. The firmware has its own driver. Phase 1 leaves the sensor awake. The logger sends it to sleep between samples.

Sleep leakage: Melexis says to hold SCL low and to omit the SCL pull-up, because of zener leakage on SCL (up to 20 µA at 3 V, 85 °C in the datasheet table). Driving SCL low against a breakout pull-up wastes more current than it saves. `SKY_SLEEP_SCL_LOW` defaults off until the pull-up is confirmed removed.

## Breakout, still unverified

The baseline photograph shows a blue board with VIN, GND, SCL, and SDA, and a black barrel. It does not show the regulator, the pull-ups, or a local capacitor. Many similar boards use a 3.3 V LDO and 4.7 kΩ pull-ups. Some do not. Until the underside is inspected and VIN/SDA/SCL are measured:

- Power VIN from XIAO 3V3 only. Do not use 5 V.
- If there are no pull-ups, add about 4.7 kΩ from SDA to 3.3 V and from SCL to 3.3 V. The nRF internal pull-ups are a fallback, not the intended bus.
- Do not connect a 5 V pull-up to a XIAO pin. The GPIOs are not 5 V tolerant.
- Add 100 nF from the sensor supply to ground only if the breakout does not already have one. Do not stack a second capacitor without looking.

XIAO D4 is P0.04 (Wire SDA) and D5 is P0.05 (Wire SCL). That part of the proposed wiring matches the variant pin map.

## Microcontroller and flash

XIAO nRF52840 Sense, confirmed from the Seeed wiki, the Seeed variant sources, and the Puya P25Q16H datasheet V2.1:

- External flash is a P25Q16H, 16 Mbit, on QSPI pins P0.21 / P0.25 / P0.20 / P0.24 / P0.22 / P0.23. Page program 256 bytes, sector erase 4 KB, also 32 KB and 64 KB blocks. Endurance 100,000 cycles. Deep power-down is about 1 µA typical.
- The application and SoftDevice live in the internal 1 MB. This log uses the external chip and does not mount a filesystem on it.
- Layout: 4 KB meta A, 4 KB meta B, then 1.5 MiB of data at offset 8192. Each 4 KB data sector starts with a 32-byte header (generation, first sequence, last sequence). Last sequence is left erased until the sector is sealed, so the header CRC does not cover it. Records are 32-byte slots: magic, the 16-byte `SkyRecord`, CRC-16/CCITT-FALSE, commit word `0xC0DE`.
- Data slots per sector: 127. Across 384 sectors that is 48,768 records. At 288 samples a day that is about 169 days, not the 341 days of a raw 16-byte packing. The difference is the CRC slot and the sector header the baseline asks for.
- A torn program fails its CRC. Mount seals or erases that sector tail and does not advance the sequence number. The next successful sample reuses the sequence. Config and boot count are append-only meta records, so the sample path does not rewrite one metadata cell.
- The microphone power pin (P1.10) is driven low. The IMU power pin (P1.08) is driven high after boot so the LSM6DS3TR-C can run its low-power wake-up detector. INT1 is P0.11 (Arduino pin 18). Seeed's examples drive those power pins high to turn the parts on. The onboard RGB LED is lit by a low output; `initVariant()` drives the pins high to turn them off. The logger lights the onboard blue LED while the radio is up and pulses red for 20 ms on a fault. Green stays off. D0 is driven high over the same radio interval for an optional external LED.

## Battery sense

Seeed schematic excerpt and variant comments:

- P0.14 (`VBAT_ENABLE`, Arduino pin 14) enables the divider when driven low. Driving it high while charging can put P0.31 above its 3.6 V limit. Seeed's advice is to leave the enable low whenever a cell may be connected. This firmware does that after `battery_begin()` and does not turn it back off.
- P0.31 (`PIN_VBAT`, Arduino pin 32) reads the divider. The published Sense schematic shows 1.00 MΩ over 510 kΩ, both 1%. Scale is Vbat = Vadc × 1510/510.
- The core's default ADC reference (`AR_DEFAULT`) is the 0.6 V internal reference with gain 1/6, so full scale is 3.6 V on a 12-bit reading. The firmware uses `raw × 3600 × 1510 / (4096 × 510)` millivolts.
- Checked once on 26 November 2026. The divider math read 3.96 V while a meter across the cell terminals read 4.06 V. The firmware multiplies by 4060/3960. That is one point, so it removes the error at that voltage and leaves whatever offset remains at other voltages.
- The charger is a BQ25101. P0.13 left as an input selects about 50 mA, which is what `initVariant()` does. This firmware does not change it. P0.17 is ~CHG, open drain and low while charging. Each sample records that level in flag bit 9. USB present with the cell already full reads as not charging.
- The charger does not disconnect the load. Firmware policy, chosen here and not taken from a datasheet: under 2500 mV means "no cell" (USB bench) and logging continues; 3000–3399 mV logs but does not advertise; 2500–2999 mV logs, does not advertise, and stretches the interval to 900 s until the voltage recovers.
- Do not connect the cell to 3V3. Do not charge a LiPo below 0 °C. Confirm the pack's own protection circuit; it was not visible in the listing text used here.

The MakerHawk pack's connector, polarity, protection PCB, and true dimensions are not established. Measure the cell with a meter and follow the BAT+ / BAT− silkscreen. Wire color is not a standard.

## Time and an optional RTC

RTC2 plus a phone sync meets the baseline if losing absolute time across a reset is acceptable. Records stay ordered by sequence either way. The phone's copy is what gets the corrected times: rows from before the first sync of a boot are placed from the stored RTC seconds, and rows that already had UTC are stretched so the two surrounding clock writes agree with the phone. A missing sequence does not block that, because each row carries its own second. The correction stops at a reboot. An external RTC is worth adding only if a dead battery must not create a hole in UTC. A reasonable part is an RV-3028-C7 (I2C, tens of nanoamps) with its own backup, on Wire at address 0x52. It is not on the board and the firmware does not require it.

## BLE

Custom 128-bit service `8a6f0001-4c2e-4b7a-9d15-3e6c1f2a8b40`. Layout is in `protocol/ble_protocol.md`.

Characteristics require LESC-capable encryption with Just Works bonding (`SECMODE_ENC_NO_MITM`). There is no display, so a passkey would not be usable outdoors. Just Works does not stop an active man-in-the-middle during the first pairing. That is acceptable for a personal temperature log and it is the usable option. `SKY_BLE_OPEN=1` leaves the characteristics open for a first bench test if pairing misbehaves. Default is encrypted.

Advertising is 250 ms (400 × 0.625 ms), 0 dBm, general discoverable, 128-bit service UUID in the advertising data and the name in the scan response. Nothing is advertised after a sample. A shake starts the window. The radio stops when the 30 s window ends, unless a phone is still connected, and it also stops half a second after a finished sync. A cell at the warning threshold does not open the window. Connection interval request is 15–30 ms, supervision timeout 4 s. The onboard blue LED and D0 are on for the same interval the radio is up. The onboard LED is active low. D0 is active high.

Android background scan limits are why v1 only scans while the Discover screen is open. The app does not sync by itself. The user connects and taps Sync.

## Android

Kotlin, Jetpack Compose, Room, a foreground BLE client, and MPAndroidChart. Deduplication key is the nRF FICR device id plus the sequence number. Timestamps are stored as UTC and shown in the phone's local zone. Battery percent is an interpolated LiPo open-circuit estimate and is labeled as an estimate.

## Power numbers from the baseline

The PDF's cycle is illustrative, not a measurement: 8 mA for 2 s, 3 mA average for 30 s of advertising, 20 µA for the other 268 s. Mean about 0.371 mA. At an assumed 800 mAh usable, about 90 days, excluding transfers and self-discharge. Do not quote that as this board's life. The measurement procedure is in `hardware/power_budget.md`.

## Watchdog

The nRF watchdog cannot be stopped, and this firmware keeps it running in sleep so a stuck sleep still resets. The timeout is 2 hours, which is longer than the maximum sample interval (3600 s) plus the advertising window. A hung loop is reset within that time. It is enabled only in the `logger` build.

## Simulation

`firmware/sim/mock_flash.h` and `firmware/test/host_main.cpp` exercise the log, the SMBus PEC vectors, and the temperature conversion on the host. They are not linked into the device firmware.
