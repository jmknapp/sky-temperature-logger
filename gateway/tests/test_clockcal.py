import unittest

from skytemp.clockcal import CalSample, calibrate_timestamps
from skytemp.protocol import FLAG_CLOCK_SYNC, FLAG_REBOOT, FLAG_SKY_INVALID, FLAG_AMBIENT_INVALID, FLAG_TIME_VALID


def sample(sequence, raw, flags):
    return CalSample(sequence, raw, flags, 0, 0, 3700)


def _i16(value):
    value &= 0xFFFF
    return value - 0x10000 if value >= 0x8000 else value


def clock_sync(sequence, unix, rtc, drift=0):
    return CalSample(
        sequence,
        unix,
        FLAG_CLOCK_SYNC | FLAG_TIME_VALID | FLAG_SKY_INVALID | FLAG_AMBIENT_INVALID,
        _i16(rtc),
        _i16(rtc >> 16),
        drift & 0xFFFF,
    )


class ClockCalibratorTest(unittest.TestCase):
    def test_rtc_seconds_place_rows_that_had_no_unix_time(self):
        sync = 1_700_000_900
        rows = [
            sample(1, 1, FLAG_REBOOT),
            sample(2, 300, 0),
            sample(3, 900, 0),
            clock_sync(4, sync, rtc=1200),
        ]
        times = calibrate_timestamps(rows)
        self.assertEqual(sync - 1199, times[1])
        self.assertEqual(sync - 900, times[2])
        self.assertEqual(sync - 300, times[3])
        self.assertEqual(600, times[3] - times[2])

    def test_later_sync_stretches_timestamps_already_stored(self):
        first = 1_700_000_000
        rows = [
            clock_sync(1, first, rtc=10),
            sample(2, first + 300, FLAG_TIME_VALID),
            sample(3, first + 600, FLAG_TIME_VALID),
            clock_sync(4, first + 909, rtc=910, drift=9),
        ]
        times = calibrate_timestamps(rows)
        self.assertEqual(first + 303, times[2])
        self.assertEqual(first + 606, times[3])

    def test_rows_after_the_latest_sync_keep_the_logger_time(self):
        first = 1_700_000_000
        rows = [
            clock_sync(1, first, rtc=10),
            sample(2, first + 300, FLAG_TIME_VALID),
        ]
        self.assertEqual(first + 300, calibrate_timestamps(rows)[2])

    def test_old_logs_with_every_timestamp_zero_stay_untimed(self):
        rows = [
            sample(1, 0, FLAG_REBOOT),
            sample(2, 0, 0),
            sample(3, 0, 0),
            clock_sync(4, 1_700_000_000, rtc=0),
        ]
        times = calibrate_timestamps(rows)
        self.assertNotIn(2, times)
        self.assertNotIn(3, times)

    def test_an_unknown_drift_leaves_stored_times_alone(self):
        first = 1_700_000_000
        rows = [
            clock_sync(1, first, rtc=10),
            sample(2, first + 300, FLAG_TIME_VALID),
            clock_sync(4, first + 900, rtc=910, drift=-32768),
        ]
        self.assertEqual(first + 300, calibrate_timestamps(rows)[2])

    def test_a_reboot_starts_a_new_clock(self):
        second = 1_800_000_000
        rows = [
            sample(1, 300, 0),
            sample(2, 0, FLAG_REBOOT),
            sample(3, 300, 0),
            clock_sync(4, second, rtc=600),
        ]
        times = calibrate_timestamps(rows)
        self.assertNotIn(1, times)
        self.assertEqual(second - 300, times[3])


if __name__ == "__main__":
    unittest.main()
