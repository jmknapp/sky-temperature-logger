"""Download the screen logger rows this machine does not have."""

from __future__ import annotations

import asyncio
import logging
import time

from .protocol import OP_ABORT, OP_ACK, OP_START, clock_needs_write, encode_clock, encode_request
from .screen_protocol import CLOCK, REQUEST, STATUS, STREAM, Done, Gap, Records, parse_status, parse_stream
from .screen_store import Store, format_sample

log = logging.getLogger("skytemp")

PACKET_TIMEOUT_S = 8


def _auth_error(exc: Exception) -> bool:
    text = str(exc).lower()
    needles = (
        "auth",
        "encrypt",
        "pair",
        "notauthorized",
        "not authorized",
        "insufficient",
        "0x05",
        "0x0f",
    )
    return any(needle in text for needle in needles)


async def _read_status(client):
    try:
        raw = await client.read_gatt_char(STATUS)
    except Exception as exc:
        if not _auth_error(exc):
            raise
        log.info("screen status needs encryption (%s); pairing", exc)
        await asyncio.wait_for(client.pair(), 30)
        raw = await client.read_gatt_char(STATUS)
    return parse_status(bytes(raw))


async def sync_device(client, store: Store, address: str, ble_name: str = "") -> str:
    status = await _read_status(client)
    if status is None:
        raise RuntimeError("screen status packet was not protocol version 1")
    log.info(
        "screen status records=%s oldest=%s newest=%s temp=%.2f C humidity=%.2f %% pressure=%.2f hPa battery=%s mV clock=%s firmware=%s",
        status.record_count,
        status.oldest_sequence,
        status.newest_sequence,
        status.temp_centi / 100,
        status.humidity_centi / 100,
        status.pressure_pa / 100,
        status.battery_mv,
        status.unix_time or "unset",
        status.firmware_version,
    )
    store.note_device(
        status.device_lo,
        status.device_hi,
        address,
        status.firmware_version,
        ble_name,
        status.part,
        status.die_centi,
    )
    now = int(time.time())
    if clock_needs_write(status, now):
        await client.write_gatt_char(CLOCK, encode_clock(now), response=True)
        log.info("screen clock written")
        await asyncio.sleep(0.4)
    else:
        log.info("screen clock is within %s s; leaving it", abs(status.unix_time - now))

    start = store.next_sequence(status.device_lo, status.device_hi)
    run_id = store.begin_run(address)
    inserted = 0
    duplicates = 0
    gaps = 0
    newest = status.newest_sequence
    queue: asyncio.Queue[bytes] = asyncio.Queue()
    loop = asyncio.get_running_loop()

    def on_notify(_char, data: bytearray) -> None:
        loop.call_soon_threadsafe(queue.put_nowait, bytes(data))

    try:
        await client.start_notify(STREAM, on_notify)
        await client.write_gatt_char(REQUEST, encode_request(OP_START, start), response=True)
        log.info("screen sync from sequence %s", start)
        while True:
            try:
                packet = await asyncio.wait_for(queue.get(), PACKET_TIMEOUT_S)
            except asyncio.TimeoutError:
                try:
                    await client.write_gatt_char(REQUEST, encode_request(OP_ABORT, 0), response=True)
                except Exception:
                    log.info("screen abort write did not finish")
                raise TimeoutError(
                    f"no packet for {PACKET_TIMEOUT_S} s; stored rows stay and the next sync resumes"
                )
            event = parse_stream(packet)
            if isinstance(event, Records):
                if not event.rows:
                    continue
                new, old = store.add_records(status.device_lo, status.device_hi, event.rows)
                inserted += new
                duplicates += old
                previous = inserted - new
                if previous // 500 != inserted // 500:
                    log.info("screen received %s rows", inserted)
                await client.write_gatt_char(
                    REQUEST, encode_request(OP_ACK, event.rows[-1].sequence), response=True
                )
            elif isinstance(event, Gap):
                store.add_gap(status.device_lo, status.device_hi, event.first, event.last)
                gaps += 1
                log.info("screen gap %s-%s", event.first, event.last)
                await client.write_gatt_char(REQUEST, encode_request(OP_ACK, event.last), response=True)
            elif isinstance(event, Done):
                newest = event.newest
                store.recalibrate(status.device_lo, status.device_hi)
                message = (
                    f"done sent={event.sent} newest={event.newest} "
                    f"new={inserted} duplicate={duplicates} gaps={gaps}"
                )
                store.finish_run(
                    run_id,
                    device_lo=status.device_lo,
                    device_hi=status.device_hi,
                    start_sequence=start,
                    inserted=inserted,
                    duplicates=duplicates,
                    gaps=gaps,
                    newest=newest,
                    message=message,
                )
                log.info("screen %s", message)
                sample = store.latest_sample()
                if sample is not None:
                    log.info("screen latest %s", format_sample(sample))
                return message
    except Exception as exc:
        store.finish_run(
            run_id,
            device_lo=status.device_lo,
            device_hi=status.device_hi,
            start_sequence=start,
            inserted=inserted,
            duplicates=duplicates,
            gaps=gaps,
            newest=newest,
            message=str(exc),
        )
        if inserted:
            store.recalibrate(status.device_lo, status.device_hi)
        raise
