# BLE protocol version 1

Little-endian. UUIDs below are the standard string form. Bluefruit stores the same bytes reversed; see `firmware/include/ble_uuid.h`.

Service `8a6f0001-4c2e-4b7a-9d15-3e6c1f2a8b40`

| Characteristic | UUID | Access |
| --- | --- | --- |
| Status | `8a6f0002-4c2e-4b7a-9d15-3e6c1f2a8b40` | Read, notify |
| Data request | `8a6f0003-4c2e-4b7a-9d15-3e6c1f2a8b40` | Write |
| Data stream | `8a6f0004-4c2e-4b7a-9d15-3e6c1f2a8b40` | Notify |
| Configuration | `8a6f0005-4c2e-4b7a-9d15-3e6c1f2a8b40` | Read, write |
| Clock | `8a6f0006-4c2e-4b7a-9d15-3e6c1f2a8b40` | Write |

Default security is bonding with Just Works and encrypted access. Build the logger with `-DSKY_BLE_OPEN=1` to leave them open for a bench test.

The device is discoverable only during the advertising window, 30 seconds after each sample unless reconfigured. The name is in the scan response. Active scan is required to see it.

## Record, 16 bytes

This is the logical record in notifications and in CSV. Flash adds a CRC around it; that CRC is not sent.

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u32 | sequence, starting at 1 |
| 4 | u32 | Unix UTC seconds when bit 0 is set. Otherwise RTC2 seconds since this boot |
| 8 | i16 | sky temperature, 0.01 °C |
| 10 | i16 | ambient temperature, 0.01 °C |
| 12 | u16 | battery millivolts |
| 14 | u16 | flags |

Flags:

| Bit | Meaning |
| --- | --- |
| 0 | timestamp is valid UTC |
| 1 | sensor communication failed |
| 2 | battery warning |
| 3 | battery critical |
| 4 | sky value invalid or not a temperature sample |
| 5 | ambient value invalid or not a temperature sample |
| 6 | no battery detected (USB bench) |
| 7 | reboot event |
| 8 | clock-sync event |
| 9 | charger was charging when this sample was taken |
| 10 | this sample's gap was shorter than the configured idle interval |

A reboot or clock-sync row has the sky and ambient invalid bits set. Zero in a temperature field together with the invalid bit means "not a temperature", not 0.00 °C, except on a clock-sync row. A temperature that fits in int16 but is outside the MLX90614 datasheet span is stored as measured and flagged. A temperature that does not fit in int16 is stored as 0 and flagged. It is not clipped.

On a clock-sync row the two temperature fields are the RTC2 second at the write, little-endian, low half in the sky field. `battery_mV` is the signed seconds `phone − logger` when the logger already had a clock. `0x8000` means that difference did not fit in int16, and the phone leaves the stored times alone. When the clock was unset, `battery_mV` is 0 and the phone places the earlier rows from their RTC seconds instead. The logger does not rewrite rows already in flash. A run of unset rows whose timestamps and sync RTC second are all zero is an older log, and the phone does not invent times for it.

## Status, 60 bytes

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | protocol version, 1 |
| 1 | u8 | state flags |
| 2 | i16 | latest sky, 0.01 °C |
| 4 | i16 | latest ambient, 0.01 °C |
| 6 | u16 | battery mV |
| 8 | u16 | firmware version |
| 10 | u32 | readable record count |
| 14 | u32 | oldest sequence, 0 if empty |
| 18 | u32 | newest sequence, 0 if empty |
| 22 | u32 | current Unix time, 0 if the clock is unset |
| 26 | u16 | seconds until the next sample |
| 28 | u16 | seconds left in the advertising window, 0 if not advertising |
| 30 | u32 | error bits |
| 34 | u16 | sampling interval, seconds |
| 36 | u16 | bit 0 set when the latest sample was charging. Bit 1 set when the sample time below is Unix UTC |
| 38 | u32 | nRF FICR DEVICEID[0] |
| 42 | u32 | nRF FICR DEVICEID[1] |
| 46 | u16 | erase state: 0 idle, 1 erasing, 2 finished, 3 failed |
| 48 | u32 | latest sample time, Unix UTC when bit 1 above is set, otherwise 0 |
| 52 | i16 | nRF die temperature, 0.01 °C. Older 52-byte status packets omit this |
| 54 | u16 | 1 when the die temperature was measured, otherwise 0 |
| 56 | u32 | nRF FICR INFO.PART. 0x00052840 is an nRF52840 |

State flags: bit0 advertising, bit1 connected, bit2 clock valid, bit3 sensor fault, bit4 low battery, bit5 critical battery, bit6 storage fault, bit7 no battery.

Error bits: bit0 sensor comm, bit1 sensor range, bit2 flash, bit3 clock unset, bit4 low battery, bit5 critical battery, bit6 PEC failure.

The phone dedupes on `(device_id_lo, device_id_hi, sequence)`.

## Data request, 8 bytes

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | opcode: 1 start, 2 ack, 3 abort, 4 erase, 5 live, 6 live stop |
| 1 | u8 | reserved, 0 |
| 2 | u16 | max records for start, 0 means no limit |
| 4 | u32 | start sequence, or the sequence being acknowledged |

Erase drops any transfer in progress and forgets every sample by advancing the log's live generation. The old sectors are not wiped; a later sample reuses one when it needs the space. Name, interval, and the other settings stay. The status erase field goes straight to finished. A new sample after that starts again at sequence 1.

Start at 0 is treated as 1. The device sends one notification, then waits for an ack of the sequence in that notification (the last record, or `gap_last`). It retries the same notification after 2 seconds, three times, then drops the transfer. The flash contents stay. The phone starts again at the first sequence it does not have.

## Data stream

Data batch:

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | 1 |
| 1 | u8 | record count |
| 2 | u16 | reserved, 0 |
| 4 | 16 × count | records |

Gap, sent when the requested sequence was overwritten or a stored record fails its CRC:

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | 2 |
| 1 | u8 | reserved |
| 2 | u16 | reserved |
| 4 | u32 | first missing sequence |
| 8 | u32 | last missing sequence |
| 12 | u32 | oldest sequence still stored |
| 16 | u32 | newest sequence still stored |

The phone must record that gap. Ack `gap_last`. Those samples are gone.

Done:

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | 3 |
| 1 | u8 | reserved |
| 2 | u16 | records sent in this transfer |
| 4 | u32 | newest sequence on the device |

After the done notification the logger waits 500 ms, then disconnects and stops advertising. An aborted or timed-out transfer leaves the link up. A connection that never starts a transfer stays up.

## Live sample

Opcode 5 starts live sampling. Opcode 6 stops it. A disconnect stops it as well. Starting a transfer or an erase also stops it, and starting live sampling stops a transfer already in progress. An erase that is already running ignores opcode 5.

While live sampling is on, the logger leaves the sensor awake and reads it about once a second. The bus stays idle between those reads. The adaptive interval is unchanged, and these readings are not appended to the log. A stored sample that comes due during the run is still written, and that reading is notified as a live point too.

Notification on the data stream, 10 bytes:

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u8 | 4 |
| 1 | u8 | flags, the low 8 bits of a record's flags. Sky invalid is bit 4 |
| 2 | i16 | sky temperature, 0.01 °C |
| 4 | i16 | ambient temperature, 0.01 °C |
| 6 | u32 | `millis()` on the logger when it read the sensor |

The phone stamps the point with its own clock when the notification arrives and draws the last five minutes. A sky-invalid reading is shown and left off the line.

Notifications are sized to the negotiated ATT payload (`MTU − 3`), with at most 8 records per batch.

## Configuration, 32 bytes

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u16 | sampling interval, seconds |
| 2 | u16 | advertising duration, seconds |
| 4 | u16 | advertising interval, milliseconds |
| 6 | u16 | sensor settle, milliseconds |
| 8 | char[16] | UTF-8 name, NUL padded |
| 24 | u16 | radio wakeup period, minutes. 0 means the default |

Out-of-range writes are clamped and the clamped value is what a later read returns.

| Field | Allowed | Default |
| --- | --- | --- |
| Sampling | 30–3600 s | 300 |
| Advertising duration | 5–120 s | 30 |
| Advertising interval | 100–1000 ms | 250 |
| Settle | 250–5000 ms | 1000 |
| Radio wakeup | 5–1440 min | 5 |

The configured sample interval is the longest gap. After a stored sky reading the logger sets the next gap so that, at the sky temperature's last rate of change, the sky would move about 1.50 °C before the next sample. The gap is at least 5 seconds, lengthens by at most 3/2 from one sample to the next, and never exceeds the configured interval. When the rate just seen would itself choose a gap of 60 seconds or less, later gaps stay at 60 seconds or under for 6 minutes. The ceiling only shortens a gap. A missing sky reading lengthens the gap the same way and does not move the baseline. The sample that sees a change keeps the previous gap; bit 10 marks a sample whose own gap was shorter than the configured interval. Below 3.0 V the gap is 900 seconds. The name is applied on the next advertising start. Settle below 250 ms is rejected because the datasheet's typical first-result time after wake or power-up is 0.25 s. A stored wakeup of 0 is an older config and is kept as 5 minutes. The logger opens one advertising window at boot, then another each wakeup period, for the advertising duration. A shake still opens a window on its own. USB power still keeps the radio discoverable.

## Clock, 8 bytes

| Offset | Type | Field |
| --- | --- | --- |
| 0 | u32 | Unix UTC seconds |
| 4 | u16 | metadata version, write 1 |
| 6 | u16 | reserved, 0 |

Values before 1700000000 are ignored. A successful write sets the RTC2 offset and appends a clock-sync event record carrying the fields above. The phone then corrects its own copy of the rows from that boot.
