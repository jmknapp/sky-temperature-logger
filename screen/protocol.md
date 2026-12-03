# Screen BLE protocol version 1

Little-endian. Service `8a6f0101-4c2e-4b7a-9d15-3e6c1f2a8b40`.

The sky logger uses `8a6f0001-…`. A client built for that service does not match this one. Characteristic layout is the same idea: status, request, stream, configuration, clock, with the UUID clock nibble `0102` through `0106` in place of `0002` through `0006`.

The `screen` firmware image is built with `SKY_BLE_OPEN=1`, same as the current sky logger image, so the characteristics are open. A build without that flag requires Just Works bonding.

Advertising is 250 ms, 0 dBm, name `ScreenLog` unless the configuration has been changed. The name is in the scan response. Nothing is advertised after a sample. A shake, a scheduled wakeup (default 5 minutes), or USB power opens the window. The default sample interval is 60 s. On battery, a connection that receives no request for 60 seconds is dropped, unless live view is on. Live view holds the link. A sync in progress holds it too. USB leaves the link up. The static address is `C0:01:72:63:53:41`, which is not the sky logger's address.

## Record, 20 bytes

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u32 | sequence, starting at 1 |
| 4 | u32 | Unix UTC seconds when bit 0 is set. Otherwise RTC2 seconds since this boot |
| 8 | i16 | temperature, 0.01 °C |
| 10 | u16 | relative humidity, 0.01 %RH |
| 12 | u32 | station pressure, pascals |
| 16 | u16 | battery millivolts |
| 18 | u16 | flags |

Flags:

| Bit | Meaning |
| --- | --- |
| 0 | timestamp is valid UTC |
| 1 | sensor communication failed |
| 2 | battery warning |
| 3 | battery critical |
| 4 | temperature invalid or not a measurement |
| 5 | humidity invalid or not a measurement |
| 6 | no battery detected |
| 7 | reboot event |
| 8 | clock-sync event |
| 9 | charger was charging |
| 10 | pressure invalid or not a measurement |

A value outside the datasheet operating range is stored as measured and flagged. Temperature that does not fit in int16 is stored as 0 and flagged. Humidity is clamped to 0–100 %RH by the compensation formula. Pressure of 0 from the compensation (a zero calibration term) is stored as 0 and flagged.

On a clock-sync row the temperature and humidity fields hold the RTC2 second, low half in temperature. `battery_mV` is `phone − logger` seconds when a clock was already set, or 0 when it was not. `0x8000` means that difference did not fit in int16. Pressure is 0. The three invalid bits are set. The logger does not rewrite rows already in flash.

## Status, 64 bytes

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | protocol version, 1 |
| 1 | u8 | state flags |
| 2 | i16 | latest temperature, 0.01 °C |
| 4 | u16 | latest humidity, 0.01 %RH |
| 6 | u32 | latest station pressure, pascals |
| 10 | u16 | battery mV |
| 12 | u16 | firmware version |
| 14 | u32 | readable record count |
| 18 | u32 | oldest sequence, 0 if empty |
| 22 | u32 | newest sequence, 0 if empty |
| 26 | u32 | current Unix time, 0 if the clock is unset |
| 30 | u16 | seconds until the next sample |
| 32 | u16 | seconds left in the advertising window |
| 34 | u32 | error bits |
| 38 | u16 | sampling interval, seconds |
| 40 | u16 | bit 0 charging, bit 1 sample time below is Unix UTC |
| 42 | u32 | nRF FICR DEVICEID[0] |
| 46 | u32 | nRF FICR DEVICEID[1] |
| 50 | u16 | erase state: 0 idle, 1 erasing, 2 finished, 3 failed |
| 52 | u32 | latest sample time |
| 56 | i16 | nRF die temperature, 0.01 °C. Older 56-byte status packets omit this |
| 58 | u16 | 1 when the die temperature was measured, otherwise 0 |
| 60 | u32 | nRF FICR INFO.PART. 0x00052840 is an nRF52840 |

State flags match the sky logger: advertising, connected, clock valid, sensor fault, low battery, critical battery, storage fault, no battery.

Error bits: sensor comm, sensor range, flash, clock unset, low battery, critical battery, wrong chip (not a BME280).

## Requests, stream, clock

The request opcodes, the ack flow, the gap record, and the clock write are the same as [../protocol/ble_protocol.md](../protocol/ble_protocol.md). Records in a data batch are 20 bytes, so a notification carries fewer of them. The done packet is unchanged.

Erase forgets samples by advancing the log generation. The name and the interval stay.

## Live sample

Opcode 5 starts it. Opcode 6 stops it. Readings are notified and not written. The period is 5 s, not 1 s. A stored sample that comes due during the run is still written, and that reading is notified too.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | 4 |
| 1 | u8 | reserved, 0 |
| 2 | u16 | flags |
| 4 | i16 | temperature, 0.01 °C |
| 6 | u16 | humidity, 0.01 %RH |
| 8 | u32 | station pressure, pascals |
| 12 | u32 | `millis()` when the sensor was read |

## Configuration

The 32-byte configuration block is the same layout as the sky logger. The screen image clamps the conversion wait to 50–500 ms, default 100 ms. That wait is how long the firmware polls the BME280 measuring bit. The sample interval, advertising, and radio wakeup use the same limits as the sky logger. The default name is `ScreenLog`.

There is no adaptive interval. Air in a screen does not need the sky logger's rate tracker. The configured interval is the gap, except below 3.0 V, where the gap is 900 s.
