# Mounting

The Stevenson screen is the radiation shield. This logger does not add another one. The BME280 vent has to see the air the screen is mixing, and the heat from the Sense has to stay out of that air.

Bosch states that the temperature the chip reports depends on the PCB temperature, self-heating of the element, and the ambient air, and that it is typically above the ambient air. One forced measurement every five minutes is a short pulse: temperature, pressure, and humidity together take about 44 ms at the oversampling used here, then the chip sleeps at about 0.1 µA. The larger bias is a regulator or a radio sitting in the same still pocket of air as the sensor.

## Placement

- Hang the module near the middle of the screen, vent hole open to the airflow. Do not put it against a louver, and do not face the vent into a solid wall.
- Do not cover the vent with tape, conformal coat, or a gasket. Do not pot the module.
- Keep the XIAO, the cell, and the USB plug low in the screen, or in a small box under the floor of the screen, with the sensor leads going up. The antenna end of the XIAO is the end opposite the USB-C plug. Keep that end clear of the cell and of metal.
- The I2C run wants to stay short at 100 kHz. A lead of a few tens of centimetres inside the screen is the intended layout. A cable that leaves the screen and runs a metre to a remote box is the wrong fix. Move the Sense into the screen instead.
- The sensor module itself is not in a sealed enclosure. A sealed box is a second, worse screen. The Sense and the cell can sit in an open holder, or in a box that is vented and below the sensor. Rain stays off because the screen is the shelter.
- Leave a path for water that condenses on the louvers. The module should not be the low point that collects drips.

Humidity outside 0–100 %RH, including condensation on the vent, is outside the operating range. Bosch recommends a reconditioning bake after that. A wet vent reads the water. Wipe it when you service the screen. There is no heater in this design.

## What the numbers mean

These are the datasheet figures for the bare sensor (BST-BME280-DS002), not a calibration of this build:

| Quantity | Datasheet |
| --- | --- |
| Temperature | ±0.5 °C at 25 °C, and ±0.5 °C from 0 °C to 65 °C. Below 0 °C the stated figures are wider and are marked as targets |
| Humidity | ±3 %RH from 20 %RH to 80 %RH at 25 °C |
| Pressure | ±1.0 hPa from 300 hPa to 1100 hPa, 0 °C to 65 °C |

The log stores station pressure in pascals. Reducing it to sea level needs the height of the screen, and that belongs with the reader of the log, not in the firmware.

This is a personal screen instrument. It is not a calibrated climate-station thermometer.

## Radio

Shake the board to advertise. The onboard blue LED, and D0, are on while the radio is up. A finished sync on battery drops the link. USB power leaves the radio discoverable so a bench session can stay connected. The sky phone app will not see this device: the service UUID is different.
