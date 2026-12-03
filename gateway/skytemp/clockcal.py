"""Place unset rows and stretch stored UTC between clock-sync records.

This is the phone's ClockCalibrator. Flash is left as the logger wrote it.
A reboot starts a new RTC, so a correction does not cross that row.
"""

from __future__ import annotations

from dataclasses import dataclass

from .protocol import EVENT_FLAGS, FLAG_CLOCK_SYNC, FLAG_REBOOT, FLAG_TIME_VALID

OLDEST_UNIX = 1_600_000_000


@dataclass(frozen=True, slots=True)
class CalSample:
    sequence: int
    raw_timestamp: int
    flags: int
    sky_centi: int
    ambient_centi: int
    battery_mv: int


def calibrate_timestamps(rows: list[CalSample]) -> dict[int, int]:
    out: dict[int, int] = {}
    if not rows:
        return out
    start = 0
    for index, row in enumerate(rows):
        if index != start and row.flags & FLAG_REBOOT:
            _calibrate_boot(rows[start:index], out)
            start = index
    _calibrate_boot(rows[start:], out)
    return out


def _calibrate_boot(boot: list[CalSample], out: dict[int, int]) -> None:
    previous: int | None = None
    start = 0
    for index, row in enumerate(boot):
        if row.flags & FLAG_CLOCK_SYNC == 0:
            continue
        span = boot[start:index]
        _place_from_rtc(span, row, out)
        _place_from_drift(span, previous, row, out)
        if row.raw_timestamp >= OLDEST_UNIX:
            out[row.sequence] = row.raw_timestamp
        previous = row.raw_timestamp
        start = index + 1
    for row in boot[start:]:
        if row.flags & FLAG_TIME_VALID and row.flags & EVENT_FLAGS == 0 and row.raw_timestamp >= OLDEST_UNIX:
            out[row.sequence] = row.raw_timestamp


def _packed_rtc(row: CalSample) -> int:
    return (row.sky_centi & 0xFFFF) | ((row.ambient_centi & 0xFFFF) << 16)


def _signed16(value: int) -> int:
    value &= 0xFFFF
    return value - 0x10000 if value >= 0x8000 else value


def _tdiv(numer: int, denom: int) -> int:
    sign = 1
    if numer < 0:
        numer = -numer
        sign = -sign
    if denom < 0:
        denom = -denom
        sign = -sign
    return sign * (numer // denom)


def _place_from_rtc(span: list[CalSample], sync: CalSample, out: dict[int, int]) -> None:
    untimed = [row for row in span if row.flags & FLAG_TIME_VALID == 0 and row.flags & FLAG_CLOCK_SYNC == 0]
    if not untimed:
        return
    rtc_at_sync = _packed_rtc(sync)
    if max(row.raw_timestamp for row in untimed) == 0 and rtc_at_sync == 0 and len(untimed) > 1:
        return
    for row in untimed:
        if row.raw_timestamp > rtc_at_sync:
            continue
        utc = sync.raw_timestamp - (rtc_at_sync - row.raw_timestamp)
        if utc >= OLDEST_UNIX:
            out[row.sequence] = utc


def _place_from_drift(
    span: list[CalSample],
    previous: int | None,
    sync: CalSample,
    out: dict[int, int],
) -> None:
    timed = [row for row in span if row.flags & FLAG_TIME_VALID and row.flags & EVENT_FLAGS == 0]
    if not timed:
        return
    drift = _signed16(sync.battery_mv)
    if previous is None or drift == -32768:
        for row in timed:
            if row.raw_timestamp >= OLDEST_UNIX:
                out[row.sequence] = row.raw_timestamp
        return
    logger_now = sync.raw_timestamp - drift
    denominator = logger_now - previous
    numerator = sync.raw_timestamp - previous
    if denominator <= 0:
        for row in timed:
            if row.raw_timestamp >= OLDEST_UNIX:
                out[row.sequence] = row.raw_timestamp
        return
    for row in timed:
        elapsed = row.raw_timestamp - previous
        out[row.sequence] = previous + _tdiv(elapsed * numerator, denominator)
