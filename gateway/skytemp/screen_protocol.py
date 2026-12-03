"""Screen BLE protocol version 1. Layout matches firmware/src/screen_codec.cpp."""

from __future__ import annotations

import struct
from dataclasses import dataclass

from .protocol import (
    BATCH_DATA,
    BATCH_DONE,
    BATCH_GAP,
    STATUS_CLOCK_VALID,
    STATUS_MARK_CHARGING,
    STATUS_MARK_SAMPLE_TIME,
    CLOCK_MIN_UNIX,
    Done,
    Gap,
)

PROTOCOL_VERSION = 1
RECORD_BYTES = 20
STATUS_BYTES = 56

FLAG_TIME_VALID = 1
FLAG_SENSOR_ERROR = 1 << 1
FLAG_BATTERY_WARN = 1 << 2
FLAG_BATTERY_CRITICAL = 1 << 3
FLAG_TEMP_INVALID = 1 << 4
FLAG_HUMIDITY_INVALID = 1 << 5
FLAG_NO_BATTERY = 1 << 6
FLAG_REBOOT = 1 << 7
FLAG_CLOCK_SYNC = 1 << 8
FLAG_CHARGING = 1 << 9
FLAG_PRESSURE_INVALID = 1 << 10
EVENT_FLAGS = FLAG_REBOOT | FLAG_CLOCK_SYNC

SERVICE = "8a6f0101-4c2e-4b7a-9d15-3e6c1f2a8b40"
STATUS = "8a6f0102-4c2e-4b7a-9d15-3e6c1f2a8b40"
REQUEST = "8a6f0103-4c2e-4b7a-9d15-3e6c1f2a8b40"
STREAM = "8a6f0104-4c2e-4b7a-9d15-3e6c1f2a8b40"
CONFIG = "8a6f0105-4c2e-4b7a-9d15-3e6c1f2a8b40"
CLOCK = "8a6f0106-4c2e-4b7a-9d15-3e6c1f2a8b40"
ADDRESS = "C0:01:72:63:53:41"


@dataclass(frozen=True, slots=True)
class ScreenRecord:
    sequence: int
    timestamp: int
    temp_centi: int
    humidity_centi: int
    pressure_pa: int
    battery_mv: int
    flags: int


@dataclass(frozen=True, slots=True)
class Status:
    state_flags: int
    temp_centi: int
    humidity_centi: int
    pressure_pa: int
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
    erase_state: int
    die_centi: int | None = None
    part: int | None = None

    @property
    def clock_valid(self) -> bool:
        return bool(self.state_flags & STATUS_CLOCK_VALID) and self.unix_time >= CLOCK_MIN_UNIX


@dataclass(frozen=True, slots=True)
class Records:
    rows: tuple[ScreenRecord, ...]


StreamEvent = Records | Gap | Done


def parse_record(data: bytes, offset: int = 0) -> ScreenRecord:
    sequence, timestamp, temp, humidity, pressure, battery, flags = struct.unpack_from(
        "<IIhHIHH", data, offset
    )
    return ScreenRecord(sequence, timestamp, temp, humidity, pressure, battery, flags)


def parse_status(data: bytes) -> Status | None:
    if len(data) < STATUS_BYTES or data[0] != PROTOCOL_VERSION:
        return None
    (
        _version,
        state_flags,
        temp,
        humidity,
        pressure,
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
        erase_state,
        sample_unix,
    ) = struct.unpack_from("<BBhHIHHIIIIHHIHHIIHI", data)
    die_centi = None
    part = None
    if len(data) >= 64:
        die_raw, die_valid = struct.unpack_from("<hH", data, 56)
        part = struct.unpack_from("<I", data, 60)[0]
        if die_valid:
            die_centi = die_raw
    return Status(
        state_flags=state_flags,
        temp_centi=temp,
        humidity_centi=humidity,
        pressure_pa=pressure,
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
        erase_state=erase_state,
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
