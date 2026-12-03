# Enclosure

Zulkit ABS box, 63 × 58 × 35 mm outside, clear screw-down lid, listed as IP65 before it is modified. Amazon B0G2JGH198. The interior, the screw posts, and the lid thickness are not in the listing. Measure them before drilling.

The XIAO module is about 21 × 17.5 mm. The DCI barrel is about 20.2 mm tall and 9.1 mm in diameter, so it has to leave the box. The baseline photo shows that barrel on a small blue board. Measure the board too. The reported cell is about 40 × 30 × 8 mm (803040). Confirm the cell you actually received.

## Optical path

The clear lid is not an infrared window. Acrylic and polycarbonate block the band this sensor uses. The aperture has to be a hole, with the barrel's lens looking at open sky. Do not glaze it with the leftover lid plastic, glass, or a "clear" window unless you have measured that window's transmission from roughly 5 µm to 14 µm and recalibrated.

The DCI lens is uncoated silicon, not the coated 5.5–14 µm filter used on the wide-angle parts. Sun in the 5° beam will be the reading. A shade must stay outside that cone. At 20 mm above the lens, a 5° full angle is only a few millimetres of radius; give the hole at least 10 mm clear diameter and keep hardware out of a 10° cone so the barrel, not the hole, sets the field.

Dew, frost, and rain on the lens make the sensor read the water, not the sky. A sky-facing hole will collect them. There is no heater in this design; a heater would dominate the power budget. Treat a sudden jump of sky temperature toward ambient as likely contamination, and wipe the lens when you service the box.

## Mechanical

- Battery on the floor, held with a non-conductive strap. Keep it off the antenna, which is the end of the XIAO opposite the USB-C plug.
- XIAO on insulated standoffs, USB reachable if you can, antenna clear of the cell and of screws.
- Sensor near the lid, barrel through a close hole, gasket or a bead of neutral-cure silicone on the can flange. Do not get sealant on the lens. Do not pot the can in a way that conducts the lid's temperature into the package. Narrow-field parts are specifically sensitive to gradients across the can.
- Strain-relieve the four sensor wires.
- The onboard blue LED shows through the clear lid while Bluetooth is advertising or a phone is connected. An optional external LED can still use D0, through 2.2 kΩ, cathode to GND, outside the sensor's cone.
- A Gore-style vent plus a small desiccant pack deals with pressure and internal condensation better than a perfectly sealed box that pumps moist air past the seal.
- Drilling the lid voids the factory IP65 claim. Leak-test a dummy assembly (no electronics) before the logger goes in.

Paint or leave the box a light color. A dark lid in sun will heat the sensor and bias both channels.

## Fit check before cutting

Screw-post clearance, battery thickness, breakout thickness, barrel diameter, and where the wires have to bend. If the cell plus the XIAO plus the breakout do not stack inside the measured interior, change the mounting rather than forcing it.
