"""Scan until a logger advertises, then download the rows this machine does not have.

One process watches the sky logger and the screen logger. BlueZ allows a
single discovery session, so a second scanner would hide one of them.
"""

from __future__ import annotations

import asyncio
import logging
import signal
import time
from pathlib import Path

from .agent import Bluez
from .protocol import (
    CLOCK,
    OP_ABORT,
    OP_ACK,
    OP_START,
    REQUEST,
    SERVICE,
    STATUS,
    STREAM,
    Done,
    Gap,
    Records,
    clock_needs_write,
    encode_clock,
    encode_request,
    parse_status,
    parse_stream,
    service_uuids,
)
from .screen_protocol import ADDRESS as SCREEN_ADDRESS
from .screen_protocol import SERVICE as SCREEN_SERVICE
from .screen_service import sync_device as sync_screen
from .screen_store import Store as ScreenStore
from .screen_store import default_db_path as default_screen_db_path
from .store import Store, format_sample

log = logging.getLogger("skytemp")


def refresh_page(sky_db: Path, screen_db: Path) -> None:
    try:
        from .webpub import publish

        path = publish(sky_db, screen_db)
        log.info("updated %s", path)
    except Exception as exc:
        log.warning("could not update the web page: %s", exc)

PACKET_TIMEOUT_S = 8
SCAN_HEARTBEAT_S = 600
SCAN_RESTART_S = 60
QUIET_AFTER_SYNC_S = 30
NO_ADAPTER_WAIT_S = 30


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
        log.info("status needs encryption (%s); pairing", exc)
        await asyncio.wait_for(client.pair(), 30)
        raw = await client.read_gatt_char(STATUS)
    return parse_status(bytes(raw))


async def sync_device(client, store: Store, address: str, ble_name: str = "") -> str:
    status = await _read_status(client)
    if status is None:
        raise RuntimeError("status packet was not protocol version 1")
    log.info(
        "status records=%s oldest=%s newest=%s battery=%s mV clock=%s firmware=%s",
        status.record_count,
        status.oldest_sequence,
        status.newest_sequence,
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
        log.info("clock written")
        await asyncio.sleep(0.4)
    else:
        log.info("logger clock is within %s s; leaving it", abs(status.unix_time - now))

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
        log.info("sync from sequence %s", start)
        while True:
            try:
                packet = await asyncio.wait_for(queue.get(), PACKET_TIMEOUT_S)
            except asyncio.TimeoutError:
                try:
                    await client.write_gatt_char(REQUEST, encode_request(OP_ABORT, 0), response=True)
                except Exception:
                    log.info("abort write did not finish")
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
                    log.info("received %s rows", inserted)
                await client.write_gatt_char(
                    REQUEST, encode_request(OP_ACK, event.rows[-1].sequence), response=True
                )
            elif isinstance(event, Gap):
                store.add_gap(status.device_lo, status.device_hi, event.first, event.last)
                gaps += 1
                log.info("gap %s-%s", event.first, event.last)
                await client.write_gatt_char(REQUEST, encode_request(OP_ACK, event.last), response=True)
            elif isinstance(event, Done):
                newest = event.newest
                store.recalibrate(status.device_lo, status.device_hi)
                message = f"done sent={event.sent} newest={event.newest} new={inserted} duplicate={duplicates} gaps={gaps}"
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
                log.info(message)
                sample = store.latest_sample()
                if sample is not None:
                    log.info("latest %s", format_sample(sample))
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


def _which_logger(device, adv) -> str | None:
    uuids = service_uuids(getattr(adv, "service_uuids", ()))
    if SERVICE in uuids:
        return "sky"
    if SCREEN_SERVICE in uuids:
        return "screen"
    address = str(getattr(device, "address", "") or "").upper()
    if address == SCREEN_ADDRESS:
        return "screen"
    return None


async def _scan_until_found(adapter: str | None, stop: asyncio.Event, quiet_until: dict[str, float]):
    from bleak import BleakScanner

    loop = asyncio.get_running_loop()
    found: asyncio.Future = loop.create_future()

    def on_detect(device, adv) -> None:
        if found.done():
            return
        address = str(getattr(device, "address", "") or "").upper()
        if time.monotonic() < quiet_until.get(address, 0):
            return
        kind = _which_logger(device, adv)
        if kind is None:
            return

        def publish() -> None:
            if not found.done():
                found.set_result((device, adv, kind))

        loop.call_soon_threadsafe(publish)

    kwargs = {"adapter": adapter} if adapter else {}
    scanner = BleakScanner(
        detection_callback=on_detect,
        service_uuids=[SERVICE, SCREEN_SERVICE],
        scanning_mode="active",
        **kwargs,
    )
    await scanner.start()
    # BlueZ hides a repeat of the same advertisement. Restarting the scan
    # lets the next 30-second window show up again.
    deadline = loop.time() + SCAN_RESTART_S
    try:
        while not stop.is_set() and loop.time() < deadline:
            sleeper = asyncio.create_task(asyncio.sleep(30))
            stopper = asyncio.create_task(stop.wait())
            await asyncio.wait({found, sleeper, stopper}, return_when=asyncio.FIRST_COMPLETED)
            for task in (sleeper, stopper):
                if not task.done():
                    task.cancel()
            await asyncio.gather(sleeper, stopper, return_exceptions=True)
            if found.done():
                return found.result()
        return None
    finally:
        await scanner.stop()


async def _watch_deletes(store, screen_store, stop: asyncio.Event) -> None:
    from .delete_req import apply_delete_request

    while not stop.is_set():
        try:
            if apply_delete_request(store, screen_store):
                log.info("applied a delete request from the web page")
        except Exception:
            log.warning("delete request failed", exc_info=True)
        try:
            await asyncio.wait_for(stop.wait(), 1.0)
        except asyncio.TimeoutError:
            pass


async def run(db_path: Path, adapter: str | None = None, screen_db_path: Path | None = None) -> None:
    from bleak import BleakClient
    from bleak.exc import BleakError

    store = Store(db_path)
    screen_path = screen_db_path or default_screen_db_path()
    screen_store = ScreenStore(screen_path)
    bluez = Bluez()
    stop = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        try:
            loop.add_signal_handler(sig, stop.set)
        except NotImplementedError:
            pass

    log.info("sky database %s", db_path)
    log.info("screen database %s", screen_path)
    log.info("scanning for sky %s and screen %s", SERVICE, SCREEN_SERVICE)
    refresh_page(db_path, screen_path)
    watcher = asyncio.create_task(_watch_deletes(store, screen_store, stop))
    next_agent = 0.0
    next_warn = 0.0
    next_heartbeat = time.monotonic() + SCAN_HEARTBEAT_S
    quiet_until: dict[str, float] = {}
    try:
        while not stop.is_set():
            now_m = time.monotonic()
            if not bluez.registered and now_m >= next_agent:
                await bluez.start()
                next_agent = now_m + SCAN_HEARTBEAT_S
            if not await bluez.power_adapters():
                if now_m >= next_warn:
                    log.warning("No Bluetooth adapter is present. Plug a BLE dongle into this machine.")
                    next_warn = now_m + SCAN_HEARTBEAT_S
                try:
                    await asyncio.wait_for(stop.wait(), NO_ADAPTER_WAIT_S)
                except asyncio.TimeoutError:
                    pass
                continue
            try:
                seen = await _scan_until_found(adapter, stop, quiet_until)
            except BleakError as exc:
                log.warning("scan failed: %s", exc)
                await asyncio.sleep(NO_ADAPTER_WAIT_S)
                continue
            if seen is None:
                if stop.is_set():
                    break
                if time.monotonic() >= next_heartbeat:
                    log.info("still scanning for the sky and screen loggers")
                    next_heartbeat = time.monotonic() + SCAN_HEARTBEAT_S
                continue
            device, adv, kind = seen
            advertised = adv.local_name or device.name or ""
            rssi = getattr(adv, "rssi", None)
            log.info("found %s %s %s rssi=%s", kind, advertised or kind, device.address, rssi)
            client = BleakClient(device, timeout=20.0)
            try:
                await client.connect()
                log.info("connected mtu=%s", getattr(client, "mtu_size", None))
                if kind == "screen":
                    await sync_screen(client, screen_store, device.address, advertised)
                else:
                    await sync_device(client, store, device.address, advertised)
            except Exception as exc:
                log.warning("%s sync failed: %s", kind, exc)
                quiet_until[str(device.address).upper()] = time.monotonic() + QUIET_AFTER_SYNC_S
                await asyncio.sleep(2)
            else:
                quiet_until[str(device.address).upper()] = time.monotonic() + QUIET_AFTER_SYNC_S
            finally:
                if client.is_connected:
                    try:
                        await client.disconnect()
                    except Exception:
                        pass
                refresh_page(db_path, screen_path)
    finally:
        watcher.cancel()
        await bluez.close()
        store.close()
        screen_store.close()
        log.info("stopped")
