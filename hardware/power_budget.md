# Power budget

No current on this page was measured on this hardware. The baseline's estimate is repeated so it is not mistaken for a result.

## Baseline illustration

| State | Assumed current | Time in a 300 s cycle |
| --- | --- | --- |
| Sample and log | 8 mA | 2 s |
| BLE advertising | 3 mA average | 30 s |
| Sleep | 20 µA | 268 s |

Mean = (8×2 + 3×30 + 0.020×268) / 300 ≈ 0.371 mA. At an assumed 800 mAh usable from the 1000 mAh pack, about 90 days. The 3 mA advertising figure is a placeholder. Transfers and self-discharge are not in it.

## What the firmware actually does

| State | Intended behavior |
| --- | --- |
| Between samples | System ON sleep via FreeRTOS idle. RTC2 runs. Radio stopped. Sensor in its SMBus sleep if the sleep command was acknowledged. QSPI flash in deep power-down (command 0xB9) between accesses. IMU powered and armed for wake-up. Microphone power pin low. Onboard green and red LEDs off. Onboard blue LED and the optional D0 LED off unless a shake opened the radio. |
| Sample | Wake sensor (SDA low ≥ 35 ms if it was asleep), wait the settle time (default 1 s) with the bus idle, one object read, one ambient read, one battery ADC conversion, one flash slot program, sometimes a 4 KB erase. |
| Advertise | Only after a shake, for the configured duration (default 30 s), 250 ms interval, 0 dBm. A sample does not start this window. The radio stays up past the window while a phone is connected, and a finished sync drops that link and leaves advertising off. |
| Low cell | Below 3.4 V and above the 2.5 V "no cell" floor, advertising stops. Below 3.0 V the interval stretches to 900 s. These thresholds are policy, not a calibrated fuel gauge. |

Datasheet anchors, not board measurements: MLX90614 Dxx runs about 1.3 mA typical and sleeps at about 2.5 µA if SCL is not leaking through a pull-up. P25Q16H deep power-down is about 1 µA. The nRF52840 System ON current with the SoftDevice is whatever the Nordic specification lists for that mode; copy a number into a life estimate only after you measure the assembled board. USB-powered current includes the charger and the USB PHY and is not the battery current.

## How to measure

Use a meter that can resolve microamps, in series with BAT+ , USB unplugged, after the log is running and the advertising window has closed.

1. Sleep: several minutes after a sample, window closed, sensor asleep. Record the stable current.
2. Sensor awake: a build that holds the MLX90614 out of sleep, radio still off.
3. One sample: current during the settle, the I2C reads, and the flash program. Note the duration.
4. Advertising: the 30 s window, phone not connected.
5. Connected transfer: phone downloading. This depends on how far behind the phone is.
6. Charge current: USB plugged in, cell attached, P0.13 untouched (about 50 mA by the Seeed setting).

Then replace the table above with those six numbers and recompute the mean. Life is usable milliamp-hours divided by that mean. Usable capacity is not 1000 mAh at a cold outdoor temperature; derate from the cell's own discharge curve once you have it.

The watchdog runs during sleep and will reset the board if a loop stops feeding it for 2 hours. That is longer than the longest sample interval so the watchdog does not fight the scheduler.
