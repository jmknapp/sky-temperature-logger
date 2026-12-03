import tempfile
import unittest
from pathlib import Path

from skytemp.screen_protocol import (
    FLAG_CLOCK_SYNC,
    FLAG_HUMIDITY_INVALID,
    FLAG_PRESSURE_INVALID,
    FLAG_REBOOT,
    FLAG_TEMP_INVALID,
    FLAG_TIME_VALID,
    ScreenRecord,
)
from skytemp.screen_store import Store


class ScreenStoreTest(unittest.TestCase):
    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        self.store = Store(Path(self._dir.name) / "screen.db")

    def tearDown(self):
        self.store.close()
        self._dir.cleanup()

    def test_resume_sequence_places_rtc_rows(self):
        sync = 1_700_000_900
        rtc = 1200
        rows = [
            ScreenRecord(1, 1, 0, 0, 0, 3700, FLAG_REBOOT),
            ScreenRecord(2, 300, 2100, 4500, 101325, 3900, 0),
            ScreenRecord(3, 900, 2110, 4510, 101300, 3890, 0),
            ScreenRecord(
                4,
                sync,
                int.from_bytes((rtc & 0xFFFF).to_bytes(2, "little"), "little", signed=True),
                (rtc >> 16) & 0xFFFF,
                0,
                0,
                FLAG_CLOCK_SYNC | FLAG_TIME_VALID | FLAG_TEMP_INVALID | FLAG_HUMIDITY_INVALID | FLAG_PRESSURE_INVALID,
            ),
        ]
        inserted, duplicates = self.store.add_records(1, 2, rows)
        self.assertEqual(4, inserted)
        self.assertEqual(0, duplicates)
        again, skipped = self.store.add_records(1, 2, rows[:2])
        self.assertEqual(0, again)
        self.assertEqual(2, skipped)
        self.assertEqual(5, self.store.next_sequence(1, 2))
        self.store.recalibrate(1, 2)
        stored = {row.sequence: row.timestamp_utc for row in self.store.for_device(1, 2)}
        self.assertEqual(sync - 900, stored[2])
        self.assertEqual(sync - 300, stored[3])
        text = self.store.export_csv()
        self.assertIn("pressure_hpa", text)
        self.assertIn("21.00", text)
        self.assertEqual("", text.splitlines()[4].split(",")[2])

    def test_clear_samples_keeps_later_rows_from_returning(self):
        self.store.add_records(3, 4, [
            ScreenRecord(1, 60, 2100, 4500, 101325, 4000, 0),
            ScreenRecord(2, 120, 2110, 4510, 101300, 3990, 0),
        ])
        self.assertEqual(2, self.store.clear_samples())
        self.assertEqual(3, self.store.next_sequence(3, 4))
        inserted, skipped = self.store.add_records(3, 4, [
            ScreenRecord(2, 120, 2110, 4510, 101300, 3990, 0),
            ScreenRecord(3, 180, 2120, 4520, 101280, 3980, 0),
        ])
        self.assertEqual(1, inserted)
        self.assertEqual(1, skipped)

    def test_gap_is_recorded_once(self):
        self.store.add_gap(1, 2, 5, 9)
        self.store.add_gap(1, 2, 5, 9)
        self.assertEqual(0, self.store.count())


if __name__ == "__main__":
    unittest.main()
