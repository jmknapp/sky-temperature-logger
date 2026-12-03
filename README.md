# Sky temperature logger

Battery-powered apparent-sky-temperature recorder. A Seeed XIAO nRF52840 Sense reads an MLX90614ESF-DCI every five minutes and keeps the samples in the onboard QSPI flash. The radio stays off until the box is shaken; a shake advertises for 30 seconds, and the onboard blue LED lights while the radio is up. D0 is driven high for that same interval if an external LED is fitted later. A Pixel 9 app downloads the missing samples, plots them, and exports CSV. When that download finishes, the logger disconnects and turns the radio off. The phone is not required for logging.

The design baseline is [`../Sky_Temperature_Logger_Illustrated.pdf`](../Sky_Temperature_Logger_Illustrated.pdf) (23 November 2026). This repository follows that baseline. It is not a claim that the hardware has been tested.

## First thing to build

Phase 1 is a USB-only sensor test. Do not connect the battery.

1. Inspect the breakout underside and the marking on the sensor can before applying power. Details are in [hardware/wiring.md](hardware/wiring.md).
2. Wire VIN to XIAO 3V3, GND to GND, SDA to D4, SCL to D5.
3. Build and flash `firmware` environment `phase1`.
4. Open a serial monitor at 115200. The sketch prints object and ambient temperature every five seconds.

```text
cd firmware
pio run -e phase1 -t upload
pio device monitor -b 115200
```

Point the barrel at the sky, then at your hand. The object temperature should move. Ambient temperature should stay near the sensor body. Do not cover the aperture with the enclosure's clear lid; that plastic is not a long-wave infrared window.

## What is in the tree

| Path | Contents |
| --- | --- |
| `firmware/` | Phase 1 USB sketch and the unattended logger (`pio run -e logger`) |
| `android/SkyMonitor/` | Pixel 9 companion app |
| `protocol/ble_protocol.md` | GATT byte layout |
| `hardware/` | Wiring, schematic, enclosure, power |
| `docs/` | Architecture, how to build, tests, field deployment |

## Defaults

| Setting | Value |
| --- | --- |
| Sample interval | 300 s, from an RTC deadline |
| Advertising | 30 s after each sample, 250 ms interval, 0 dBm |
| Sensor settle | 1000 ms with the bus quiet |
| I2C | 100 kHz, address 0x5A |
| Log | 1.5 MiB, about 169 days at 5 minutes after CRC and sector headers |

## What still needs you

The development log in [docs/development_log.md](docs/development_log.md) lists the checks that require the physical parts: breakout regulator and pull-ups, battery polarity, current measurements, and an outdoor run. None of those have been marked passed.

## Stevenson screen logger

A second image in this tree records air temperature, humidity, and station pressure from a 3.3 V BME280 for a Stevenson screen. Wiring, mounting, and the BLE layout are in [screen/README.md](screen/README.md). The companion app is [android/ScreenMonitor](android/ScreenMonitor). The sky phone app does not speak that service.
