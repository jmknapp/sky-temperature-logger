# Stevenson screen logger

Battery-powered air recorder for a Stevenson screen. A Seeed XIAO nRF52840 Sense reads a 3.3 V BME280 in forced mode, keeps temperature, humidity, and station pressure in the onboard QSPI flash, and brings the radio up when the box is shaken. The sample interval is 60 s, and the radio opens every 5 minutes. The battery policy and the shake-to-sync behavior match the sky logger.

This image has not been run on the hardware. The compensation math and the flash log are checked by the host tests.

The sky phone app looks for a different Bluetooth service and will not connect. The companion is `android/ScreenMonitor`, labeled Screen Monitor. It scans for this service, shows the latest temperature, humidity, and station pressure, and downloads the log. Phase 1 is a USB serial test. The unattended image speaks BLE, described in [protocol.md](protocol.md).

## First thing to build

Do not connect the battery.

1. Use the 3.3 V six-pin module. The part sold as a 5 V BME280 has a regulator and usually a level shifter. Those do not belong on this board. Checks are in [wiring.md](wiring.md).
2. Wire VCC to XIAO 3V3, GND to GND, SDA to D4, SCL to D5. Leave CSB open. Leave SDO open.
3. Build and flash `firmware` environment `screen1`.
4. Open a serial monitor at 115200. The sketch prints temperature, humidity, and pressure every five seconds.

```text
cd firmware
pio run -e screen1 -t upload
pio device monitor -b 115200
```

Breathe across the vent. Humidity should rise. Temperature should stay near the room. A line that says `bad-id` and `0x58` means the board is a BMP280, which has no humidity sensor.

The unattended image is `pio run -e screen`. Flash that only after the serial numbers look right. It sleeps between samples, writes the circular log, and advertises for 30 seconds after a shake. On USB the radio stays discoverable.

## Where the sensor sits

The BME280 has to be in the moving air inside the screen. A sealed project box around the sensor makes it read the box. Mounting is in [mounting.md](mounting.md).

## Defaults

| Setting | Value |
| --- | --- |
| Sample interval | 60 s, from an RTC deadline |
| Advertising | 30 s after a shake, and again every 5 minutes |
| Measurement | forced mode, temperature ×1, pressure ×16, humidity ×1, filter off |
| I2C | 100 kHz, address 0x76 unless SDO is tied to 3V3 |
| Log | same 1.5 MiB map as the sky logger, 20-byte records |

Below 3.0 V the gap stretches to 900 s and the radio stays off, same policy as the sky logger. Below 2.5 V the board is treated as running from USB with no cell.
