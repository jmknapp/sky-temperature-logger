import struct
import unittest

from skytemp.protocol import BATCH_DONE, BATCH_GAP, BATCH_LIVE
from skytemp.screen_protocol import FLAG_CHARGING, parse_record, parse_status, parse_stream


class ScreenProtocolTest(unittest.TestCase):
    def test_record_matches_firmware_layout(self):
        raw = struct.pack("<IIhHIHH", 0x01020304, 0x05060708, -1234, 4512, 101325, 4012, FLAG_CHARGING)
        rec = parse_record(raw)
        self.assertEqual(0x01020304, rec.sequence)
        self.assertEqual(0x05060708, rec.timestamp)
        self.assertEqual(-1234, rec.temp_centi)
        self.assertEqual(4512, rec.humidity_centi)
        self.assertEqual(101325, rec.pressure_pa)
        self.assertEqual(4012, rec.battery_mv)
        self.assertEqual(FLAG_CHARGING, rec.flags)

    def test_status_is_56_bytes(self):
        raw = bytearray(56)
        raw[0] = 1
        struct.pack_into("<hH", raw, 2, 2150, 4800)
        struct.pack_into("<I", raw, 6, 100850)
        struct.pack_into("<H", raw, 10, 3920)
        struct.pack_into("<I", raw, 42, 0x11223344)
        struct.pack_into("<I", raw, 46, 0x55667788)
        struct.pack_into("<H", raw, 40, 1 | 2)
        struct.pack_into("<I", raw, 52, 1_700_000_100)
        status = parse_status(bytes(raw))
        self.assertIsNotNone(status)
        self.assertEqual(2150, status.temp_centi)
        self.assertEqual(4800, status.humidity_centi)
        self.assertEqual(100850, status.pressure_pa)
        self.assertEqual(3920, status.battery_mv)
        self.assertEqual(0x11223344, status.device_lo)
        self.assertEqual(0x55667788, status.device_hi)
        self.assertTrue(status.charging)
        self.assertTrue(status.sample_time_valid)
        self.assertEqual(1_700_000_100, status.sample_unix)
        self.assertIsNone(status.die_centi)
        self.assertIsNone(status.part)

    def test_status_tail_carries_die_and_part(self):
        raw = bytearray(64)
        raw[0] = 1
        struct.pack_into("<hH", raw, 56, -125, 1)
        struct.pack_into("<I", raw, 60, 0x00052840)
        status = parse_status(bytes(raw))
        self.assertEqual(-125, status.die_centi)
        self.assertEqual(0x00052840, status.part)

    def test_one_record_fits_the_batch_header(self):
        record = struct.pack("<IIhHIHH", 7, 1_700_000_000, 2100, 5000, 101000, 4000, 1)
        packet = bytes([1, 1, 0, 0]) + record
        event = parse_stream(packet)
        self.assertEqual(1, len(event.rows))
        self.assertEqual(7, event.rows[0].sequence)
        self.assertEqual(101000, event.rows[0].pressure_pa)

    def test_gap_done_and_live(self):
        gap = bytearray(20)
        gap[0] = BATCH_GAP
        struct.pack_into("<II", gap, 4, 3, 8)
        event = parse_stream(bytes(gap))
        self.assertEqual(3, event.first)
        self.assertEqual(8, event.last)
        done = bytearray(8)
        done[0] = BATCH_DONE
        struct.pack_into("<HI", done, 2, 4, 9)
        finished = parse_stream(bytes(done))
        self.assertEqual(4, finished.sent)
        self.assertEqual(9, finished.newest)
        self.assertIsNone(parse_stream(bytes([BATCH_LIVE, 0, 0, 0])))


if __name__ == "__main__":
    unittest.main()
