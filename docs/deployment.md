# Deployment

Do these in order. Skipping ahead is how a backwards cell or a lid-covered sensor ruins the first week.

1. Phase 1 on USB. Serial temperatures look right. Battery is not connected.
2. Inspect and, if needed, correct pull-ups and decoupling. Write down what the breakout actually had.
3. Flash the `logger` image. Confirm a reboot record and a following sky record over serial, still on USB, still no battery.
4. Meter the cell. Connect it to BAT+ and BAT− only. Confirm the reported millivolts are in a LiPo range (roughly 3.4–4.2 V at rest) before you trust the scale. The scale is uncalibrated.
5. Measure sleep current with `hardware/power_budget.md`. If it is tens of milliamps, the sensor did not sleep or a pull-up is fighting SCL. Do not deploy that.
6. Pair the phone, set the clock, download, and confirm the CSV timestamps are UTC.
7. Leak-test the drilled box with no electronics in it.
8. Mount as in `hardware/enclosure.md`. Lens open to the sky, antenna clear of the cell, box a light color, desiccant inside.
9. Field checklist for the first fortnight:
   - Sequence numbers increase with no unexplained gaps other than the ones the phone was told about.
   - Clock drift versus the phone at the next sync. Write it down; the crystal ppm was not measured.
   - Sky temperature moves relative to ambient when cloud cover changes, and it is not stuck at the lid temperature.
   - Battery millivolts fall slowly. A collapse in a day means something is not sleeping.
   - Lens dew after a clear night is expected. Note it rather than "correcting" it in the firmware.
   - Do not charge the pack if it is below freezing.

The logger keeps sampling with the phone absent. If the phone waits longer than the flash retention (about 169 days at the default interval, less if sectors were abandoned after torn writes), the oldest sequences are overwritten and the next sync reports that gap. Those rows are not recoverable.
