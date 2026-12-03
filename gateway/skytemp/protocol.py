"""BLE protocol version 1. Layout matches firmware/src/codec.cpp."""

from __future__ import annotations

import struct
from dataclasses import dataclass

PROTOCOL_VERSION = 1
RECORD_BYTES = 16
STATUS_MIN_BYTES = 48
CLOCK_MIN_UNIX = 1_700_000_000
CLOCK_SKEW_SECONDS = 3

FLAG_TIME_VALID = 1
FLAG_SENSOR_ERROR = 1 << 1
FLAG_BATTERY_WARN = 1 << 2
FLAG_BATTERY_CRITICAL = 1 << 3
FLAG_SKY_INVALID = 1 << 4
FLAG_AMBIENT_INVALID = 1 << 5
FLAG_NO_BATTERY = 1 << 6
FLAG_REBOOT = 1 << 7
FLAG_CLOCK_SYNC = 1 << 8
FLAG_CHARGING = 1 << 9
FLAG_FAST_SAMPLE = 1 << 10
EVENT_FLAGS = FLAG_REBOOT | FLAG_CLOCK_SYNC

STATUS_CLOCK_VALID = 1 << 2
STATUS_MARK_CHARGING = 1
STATUS_MARK_SAMPLE_TIME = 1 << 1

OP_START = 1
OP_ACK = 2
OP_ABORT = 3
OP_LIVE = 5
OP_LIVE_STOP = 6
BATCH_DATA = 1
BATCH_GAP = 2
BATCH_DONE = 3
BATCH_LIVE = 4

SERVICE = "8a6f0001-4c2e-4b7a-9d15-3e6c1f2a8b40"
STATUS = "8a6f0002-4c2e-4b7a-9d15-3e6c1f2a8b40"
REQUEST = "8a6f0003-4c2e-4b7a-9d15-3e6c1f2a8b40"
STREAM = "8a6f0004-4c2e-4b7a-9d15-3e6c1f2a8b40"
CONFIG = "8a6f0005-4c2e-4b7a-9d15-3e6c1f2a8b40"
CLOCK = "8a6f0006-4c2e-4b7a-9d15-3e6c1f2a8b40"


@dataclass(frozen=True, slots=True)
class SkyRecord:
    sequence: int
    timestamp: int
    sky_centi: int
    ambient_centi: int
    battery_mv: int
    flags: int


@dataclass(frozen=True, slots=True)
class Status:
    state_flags: int
    sky_centi: int
    ambient_centi: int
    battery_mv: int
    firmware_version: int
    record_count: int
    oldest_sequence: int
    newest_sequence: int
    unix_time: int
    seconds_to_next_sample: int
    adv_seconds_remaining: int
    error_bits: int
    sampling_interval_s: int
    charging: bool
    sample_unix: int
    sample_time_valid: bool
    device_lo: int
    device_hi: int
    die_centi: int | None = None
    part: int | None = None

    @property
    def clock_valid(self) -> bool:
        return bool(self.state_flags & STATUS_CLOCK_VALID) and self.unix_time >= CLOCK_MIN_UNIX


@dataclass(frozen=True, slots=True)
class Records:
    rows: tuple[SkyRecord, ...]


@dataclass(frozen=True, slots=True)
class Gap:
    first: int
    last: int


@dataclass(frozen=True, slots=True)
class Done:
    sent: int
    newest: int


StreamEvent = Records | Gap | Done


def parse_record(data: bytes, offset: int = 0) -> SkyRecord:
    sequence, timestamp, sky, ambient, battery, flags = struct.unpack_from("<IIhhHH", data, offset)
    return SkyRecord(sequence, timestamp, sky, ambient, battery, flags)


def parse_status(data: bytes) -> Status | None:
    if len(data) < STATUS_MIN_BYTES or data[0] != PROTOCOL_VERSION:
        return None
    (
        _version,
        state_flags,
        sky,
        ambient,
        battery,
        firmware,
        count,
        oldest,
        newest,
        unix_time,
        seconds_to_next,
        adv_left,
        errors,
        interval,
        marks,
        device_lo,
        device_hi,
    ) = struct.unpack_from("<BBhhHHIIIIHHIHHII", data)
    sample_unix = 0
    die_centi = None
    part = None
    if len(data) >= 52:
        sample_unix = struct.unpack_from("<I", data, 48)[0]
    if len(data) >= 60:
        die_raw, die_valid = struct.unpack_from("<hH", data, 52)
        part = struct.unpack_from("<I", data, 56)[0]
        if die_valid:
            die_centi = die_raw
    return Status(
        state_flags=state_flags,
        sky_centi=sky,
        ambient_centi=ambient,
        battery_mv=battery,
        firmware_version=firmware,
        record_count=count,
        oldest_sequence=oldest,
        newest_sequence=newest,
        unix_time=unix_time,
        seconds_to_next_sample=seconds_to_next,
        adv_seconds_remaining=adv_left,
        error_bits=errors,
        sampling_interval_s=interval,
        charging=bool(marks & STATUS_MARK_CHARGING),
        sample_unix=sample_unix,
        sample_time_valid=bool(marks & STATUS_MARK_SAMPLE_TIME) and sample_unix > 0,
        device_lo=device_lo,
        device_hi=device_hi,
        die_centi=die_centi,
        part=part,
    )


def parse_stream(data: bytes) -> StreamEvent | None:
    if not data:
        return None
    kind = data[0]
    if kind == BATCH_DATA:
        count = data[1]
        if len(data) < 4 + count * RECORD_BYTES:
            return None
        rows = tuple(parse_record(data, 4 + i * RECORD_BYTES) for i in range(count))
        return Records(rows)
    if kind == BATCH_GAP:
        if len(data) < 12:
            return None
        first, last = struct.unpack_from("<II", data, 4)
        return Gap(first, last)
    if kind == BATCH_DONE:
        if len(data) < 8:
            return None
        sent, newest = struct.unpack_from("<HI", data, 2)
        return Done(sent, newest)
    return None


def encode_request(opcode: int, sequence: int, max_records: int = 0) -> bytes:
    return struct.pack("<BBHI", opcode, 0, max_records, sequence)


def encode_clock(unix_utc: int) -> bytes:
    return struct.pack("<IHH", unix_utc, 1, 0)


def clock_needs_write(status: Status, now: int, skew_seconds: int = CLOCK_SKEW_SECONDS) -> bool:
    """A clock write appends a flash row, so a caught-up gateway skips a close clock."""
    if not status.clock_valid:
        return True
    return abs(int(status.unix_time) - int(now)) > skew_seconds


def service_uuids(values) -> set[str]:
    return {str(item).lower() for item in (values or ())}
