import struct
import unittest

from skytemp.protocol import (
    BATCH_DONE,
    BATCH_GAP,
    BATCH_LIVE,
    CLOCK_SKEW_SECONDS,
    Status,
    clock_needs_write,
    encode_clock,
    encode_request,
    parse_record,
    parse_status,
    parse_stream,
)


def _status(**kwargs) -> Status:
    base = dict(
        state_flags=0,
        sky_centi=0,
        ambient_centi=0,
        battery_mv=0,
        firmware_version=1,
        record_count=0,
        oldest_sequence=0,
        newest_sequence=0,
        unix_time=0,
        seconds_to_next_sample=0,
        adv_seconds_remaining=0,
        error_bits=0,
        sampling_interval_s=300,
        charging=False,
        sample_unix=0,
        sample_time_valid=False,
        device_lo=1,
        device_hi=2,
    )
    base.update(kwargs)
    return Status(**base)


class ProtocolTest(unittest.TestCase):
    def test_record_matches_firmware_layout(self):
        raw = bytes([
            0x04, 0x03, 0x02, 0x01,
            0x08, 0x07, 0x06, 0x05,
            0x34, 0x12,
            0xCD, 0xAB,
            0xA0, 0x0F,
            0x01, 0x00,
        ])
        rec = parse_record(raw)
        self.assertEqual(0x01020304, rec.sequence)
        self.assertEqual(0x05060708, rec.timestamp)
        self.assertEqual(0x1234, rec.sky_centi)
        self.assertEqual(struct.unpack("<h", bytes([0xCD, 0xAB]))[0], rec.ambient_centi)
        self.assertEqual(4000, rec.battery_mv)
        self.assertEqual(1, rec.flags)

    def test_status_carries_device_id_and_sample_time(self):
        raw = bytearray(52)
        raw[0] = 1
        raw[6] = 0xAC
        raw[7] = 0x0F
        raw[36] = 1
        raw[38:42] = (0x11223344).to_bytes(4, "little")
        raw[48:52] = (1_700_000_100).to_bytes(4, "little")
        raw[36] = 1 | 2
        status = parse_status(bytes(raw))
        self.assertIsNotNone(status)
        self.assertEqual(4012, status.battery_mv)
        self.assertEqual(0x11223344, status.device_lo)
        self.assertTrue(status.charging)
        self.assertTrue(status.sample_time_valid)
        self.assertEqual(1_700_000_100, status.sample_unix)
        self.assertIsNone(status.die_centi)
        self.assertIsNone(status.part)

    def test_status_tail_carries_die_and_part(self):
        raw = bytearray(60)
        raw[0] = 1
        struct.pack_into("<hH", raw, 52, 2525, 1)
        struct.pack_into("<I", raw, 56, 0x00052840)
        status = parse_status(bytes(raw))
        self.assertEqual(2525, status.die_centi)
        self.assertEqual(0x00052840, status.part)

    def test_gap_and_done_packets(self):
        gap = bytearray(20)
        gap[0] = BATCH_GAP
        gap[4] = 1
        gap[8] = 7
        event = parse_stream(bytes(gap))
        self.assertEqual(1, event.first)
        self.assertEqual(7, event.last)
        done = bytearray(8)
        done[0] = BATCH_DONE
        done[2:4] = (4).to_bytes(2, "little")
        done[4:8] = (9).to_bytes(4, "little")
        finished = parse_stream(bytes(done))
        self.assertEqual(4, finished.sent)
        self.assertEqual(9, finished.newest)

    def test_live_notification_is_not_a_log_batch(self):
        packet = bytes([BATCH_LIVE, 0x10, 0x2E, 0xFB, 0x34, 0x08, 0x04, 0x03, 0x02, 0x01])
        self.assertIsNone(parse_stream(packet))

    def test_clock_and_request_sizes(self):
        self.assertEqual(8, len(encode_clock(1_700_000_000)))
        self.assertEqual(8, len(encode_request(1, 12)))

    def test_clock_write_is_skipped_when_the_logger_is_close(self):
        now = 1_700_000_000
        close = _status(state_flags=1 << 2, unix_time=now + CLOCK_SKEW_SECONDS)
        late = _status(state_flags=1 << 2, unix_time=now + CLOCK_SKEW_SECONDS + 1)
        unset = _status(unix_time=0)
        self.assertFalse(clock_needs_write(close, now))
        self.assertTrue(clock_needs_write(late, now))
        self.assertTrue(clock_needs_write(unset, now))


if __name__ == "__main__":
    unittest.main()
