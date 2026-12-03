# Wiring

Do the USB sensor test before the battery is connected. The baseline's immediate next step is four wires and a serial log, nothing else.

## Phase 1 connections

| MLX90614 breakout | XIAO nRF52840 Sense | Notes |
| --- | --- | --- |
| VIN | 3V3 | Only after the checks below |
| GND | GND | |
| SDA | D4 / P0.04 | Wire data |
| SCL | D5 / P0.05 | Wire clock |
| optional blue LED anode, through 2.2 kΩ | D0 | Cathode to GND. D0 is driven while the radio is advertising or a phone is connected. The onboard blue LED lights for that same interval. |

I2C is 100 kHz. Address 0x5A unless the EEPROM has been changed. Do not change the emissivity EEPROM; apparent sky temperature wants the factory emissivity of 1.0.

## Before power

1. Read the top of the can. It should say MLX90614ESF-DCI. The DCI die is 2.6–3.6 V. A 5 V option code (`A`) would be the wrong part for this wiring.
2. Look at the back of the breakout.
   - A small SOT-23 regulator between VIN and the sensor means VIN is not the die supply. Measure the die supply with VIN fed from 3.3 V. It must sit between 2.6 V and 3.6 V. A 3.3 V LDO fed from 3.3 V may be in dropout.
   - Resistors from SDA and SCL to a supply are the pull-ups. If they are missing, add 4.7 kΩ from each line to 3.3 V. Do not pull up to 5 V.
   - If there is no capacitor across the sensor supply, add 100 nF. If there already is one, leave it.
3. With the XIAO powered from USB and the sensor connected, measure idle SDA and SCL. Both should sit near 3.3 V. Anything near 5 V means stop and fix the pull-up rail.
4. The XIAO GPIOs are not 5 V tolerant.

## Battery, later

Connect the cell only to the BAT+ and BAT− pads, never to 3V3. The silkscreen is the pinout. Confirm with a meter that the lead you assign to BAT+ is the cell's positive terminal. The MakerHawk connector gender and wire order are not a match you can assume, and they may not plug into the XIAO at all. Solder a verified pigtail or swap the connector contacts.

Do not charge the pack below 0 °C. Confirm whether the pack has its own protection circuit before it lives outside.

## What Phase 1 should print

At 115200 baud, a line about every five seconds:

```text
object_C=12.34 ambient_C=22.10 raw_obj=0x.... raw_amb=0x....
```

`no-ack` means the address was not acknowledged: power, ground, or the pull-ups. `pec` means the SMBus checksum failed. `short-read` means the sensor stretched or dropped the transaction.

A narrow 5° sensor is sensitive to bus noise. This sketch reads once per five seconds, which is the datasheet's recommended quiet-bus pattern. Do not "fix" a noisy reading by polling faster.

Pointing at a hand should raise the object temperature relative to the open sky. Ambient should track the sensor body, not the sky.
