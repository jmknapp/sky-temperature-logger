# Schematic

This is the intended circuit. It is not a verified netlist. The breakout's regulator and pull-ups are unknown until the board is inspected. See `wiring.md` for the measurements that have to come first.

```text
USB 5 V
  |
  v
XIAO nRF52840 Sense
  3V3 ------------------+-------- VIN of MLX90614 breakout
                        |              |
                       100 nF         sensor die 2.6-3.6 V
                        |              |   (through a regulator if the
                       GND             |    breakout has one)
                        |              |
  D4 / P0.04 SDA -------+-------- SDA, open drain
  D5 / P0.05 SCL -------+-------- SCL, open drain
                        |
              4.7 k to 3V3 on SDA and on SCL
              only if the breakout does not already fit them

  BAT+ pad -------- cell positive, meter-checked
  BAT- pad -------- cell negative
  (onboard BQ25101 charges from USB, about 50 mA with P0.13 as an input)

  P0.14 low enables the 1.00 M / 510 k battery divider
  P0.31 / AIN7 reads the tap
  P1.08 high keeps the IMU on for shake-to-advertise
  P1.10 held low to keep the microphone off
  D0 -- 2.2 kΩ -- optional blue LED anode; cathode to GND
        driven high while advertising or connected
  P0.06 onboard blue LED, active low, lit for that same interval
  P0.26 red pulses 20 ms on a fault; P0.30 green stays off
```

The external flash stays on its QSPI pins (P0.20–P0.25). Do not reuse those pins.

No level shifter is in this circuit because both ends are meant to be 3.3 V. A 5 V pull-up would require a shifter the XIAO side does not have room for, and it is the wrong fix. Change the pull-up rail instead.

The optional external RTC is not in this schematic. If absolute time must survive a dead battery, add an RV-3028-C7 on SDA/SCL at 0x52 with its own backup cell, and keep the MLX90614 at 0x5A.
