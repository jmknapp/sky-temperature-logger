# Wiring

USB only until the serial test looks right. The BME280 die is 1.71 V to 3.6 V. Absolute maximum on a supply pin is 4.25 V, so 5 V is outside the rating. The XIAO `5V` pin is the USB plug and is dead on battery anyway.

## Connections

| 3.3 V GY-BME280 | XIAO nRF52840 Sense | Notes |
| --- | --- | --- |
| VCC | 3V3 | Not the 5V pin |
| GND | GND | |
| SDA | D4 / P0.04 | Wire data |
| SCL | D5 / P0.05 | Wire clock |
| CSB | leave open | The module pulls CSB up. High selects I2C. Low selects SPI |
| SDO | leave open | The module pulls SDO down, so the address is 0x76. Tie SDO to 3V3 for 0x77 |
| optional blue LED anode, through 2.2 kΩ | D0 | Cathode to GND. D0 is high while the radio is up. The onboard blue LED lights for that same interval |

I2C is 100 kHz. A 3.3 V module already has pull-ups from SDA and SCL to VCC. Do not add pull-ups to 5 V.

## Before power

1. Confirm this is the six-pin 3.3 V board: VCC, GND, SCL, SDA, CSB, SDO, and no regulator on the back. A board with a regulator between VCC and the sensor is the 5 V module. Do not power that from the XIAO.
2. With the XIAO on USB and the module connected, measure idle SDA and SCL. Both should sit near 3.3 V.
3. The XIAO pins are not 5 V tolerant. The BME280 interface pins are not either. Their limit is VDDIO + 0.3 V.

Chip id `0x60` is a BME280. Chip id `0x58` is a BMP280. The BMP280 measures pressure and temperature only. Phase 1 prints that and does not invent a humidity.

## Battery, later

Connect the cell only to the BAT+ and BAT− pads, never to 3V3. Confirm polarity with a meter against the silkscreen. Do not charge the pack below 0 °C.

## What Phase 1 should print

At 115200 baud, a line about every five seconds:

```text
temp_C=21.50 humidity_pct=45.20 pressure_hPa=1013.25 raw_t=... raw_p=... raw_h=...
```

`pressure_hPa` is station pressure. It is not reduced to sea level.

`no-ack` means the address was not acknowledged: power, ground, or the pull-ups. `bad-id` means something answered and it was not a BME280. `short-read` means the transaction ended early. `busy` means the conversion did not finish inside the wait.

The sensor is in forced mode. Each line is one measurement, then the chip returns to sleep by itself. Do not switch it to normal mode to make the numbers update faster. Normal mode keeps the die warm, and the temperature reading moves toward the board.
