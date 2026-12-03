import tempfile
import unittest
from pathlib import Path

from skytemp.protocol import FLAG_CLOCK_SYNC, FLAG_REBOOT, FLAG_SKY_INVALID, FLAG_AMBIENT_INVALID, FLAG_TIME_VALID, SkyRecord
from skytemp.store import Store


class StoreTest(unittest.TestCase):
    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        self.store = Store(Path(self._dir.name) / "sky.db")

    def tearDown(self):
        self.store.close()
        self._dir.cleanup()

    def test_resume_sequence_ignores_duplicates_and_places_rtc_rows(self):
        sync = 1_700_000_900
        rtc = 1200
        rows = [
            SkyRecord(1, 1, 0, 0, 3700, FLAG_REBOOT),
            SkyRecord(2, 300, -1800, 500, 3900, 0),
            SkyRecord(3, 900, -1200, 510, 3890, 0),
            SkyRecord(
                4,
                sync,
                int.from_bytes((rtc & 0xFFFF).to_bytes(2, "little"), "little", signed=True),
                int.from_bytes(((rtc >> 16) & 0xFFFF).to_bytes(2, "little"), "little", signed=True),
                0,
                FLAG_CLOCK_SYNC | FLAG_TIME_VALID | FLAG_SKY_INVALID | FLAG_AMBIENT_INVALID,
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
        self.assertIn("sky_temp_c", text)
        self.assertIn("-18.00", text)
        self.assertTrue(text.splitlines()[4].split(",")[2] == "")

    def test_clear_samples_keeps_later_rows_from_returning(self):
        self.store.add_records(1, 2, [
            SkyRecord(1, 300, -1800, 500, 3900, 0),
            SkyRecord(2, 600, -1700, 510, 3890, 0),
        ])
        self.store.add_gap(1, 2, 5, 9)
        self.assertEqual(2, self.store.clear_samples())
        self.assertEqual(0, self.store.count())
        self.assertEqual(3, self.store.next_sequence(1, 2))
        inserted, skipped = self.store.add_records(1, 2, [
            SkyRecord(2, 600, -1700, 510, 3890, 0),
            SkyRecord(3, 900, -1600, 520, 3880, 0),
        ])
        self.assertEqual(1, inserted)
        self.assertEqual(1, skipped)
        self.assertEqual(4, self.store.next_sequence(1, 2))

    def test_gap_is_recorded_once(self):
        self.store.add_gap(1, 2, 5, 9)
        self.store.add_gap(1, 2, 5, 9)
        self.assertEqual(0, self.store.count())


if __name__ == "__main__":
    unittest.main()
