# Testing

Automated checks live in `firmware/test/host_main.cpp`. They do not touch hardware, and they must not be described as a hardware pass.

| Test | What it checks |
| --- | --- |
| PEC | Sleep command bytes `B4 FF` produce PEC `E8`. The datasheet read example `B4 07 B5 D2 3A` produces PEC `30`. |
| Temperature | Raw `0x3AD2` is 28.01 °C. Raw `0x27AD` is −70.01 °C. Raw `0x7FFF` does not fit in int16 and is flagged, not clipped. |
| Record bytes | Sequence `0x01020304`, timestamp `0x05060708`, sky `0x1234`, ambient `0xABCD`, 4000 mV, flags 1 pack to the little-endian vector in the test. |
| Reboot persistence | Three records survive a remount. A reboot event keeps its flag and does not claim a valid time. |
| Clock sync record | A reboot stores its RTC second with the time-valid flag clear. A clock-sync row stores UTC in the timestamp, the RTC second across the two temperature fields, and the phone-minus-logger seconds in the battery field. |
| Wrap | On the small geometry (4 sectors, 7 data slots each), record 29 makes sequences 1–7 unreadable and leaves 8 as the oldest. |
| Torn program | A program that dies after 4 bytes does not consume a sequence. After remount the retry is sequence 2. |
| Corrupt slot | Flipping a payload byte yields a one-sequence gap and the neighbors still read back. |
| Config | Name and interval survive remount. Out-of-range values clamp. Boot count increments. |
| Overwrite gap | A reader that asks for sequence 1 after the wrap is told that 1–7 are gone. |

## Hardware checks that have not been run

1. I2C detect and a plausible object/ambient pair on the real DCI, including a hand versus sky.
2. Five-minute RTC spacing against a watch, then against the phone after sync.
3. Current in sleep, during a sample, and while advertising, USB unplugged.
4. One thousand records, a reset, and a deliberate power cut.
5. Pixel 9 discovery inside a 30-second window, bonding, a download, the logger dropping the link when the sync finishes, and a later shake whose resume has no duplicate rows.
6. Charts and a CSV opened in a spreadsheet.
7. A leak test of a drilled dummy box, then a 7- to 14-day outdoor run.

Do not mark those done from this repository.
