"""Bench sync over BLE from a PC, following protocol/ble_protocol.md.

Needs a logger built with SKY_BLE_OPEN=1 (no pairing) and `pip install bleak`.
"""

import asyncio
import struct
import sys
import time

from bleak import BleakClient, BleakScanner

BASE = "8a6f{:04x}-4c2e-4b7a-9d15-3e6c1f2a8b40"
SERVICE = BASE.format(1)
STATUS = BASE.format(2)
REQUEST = BASE.format(3)
STREAM = BASE.format(4)
CLOCK = BASE.format(6)

OP_START, OP_ACK = 1, 2


def request(op, seq, max_records=0):
    return struct.pack("<BBHI", op, 0, max_records, seq)


async def main(start_seq):
    print("scanning")
    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: SERVICE in [u.lower() for u in ad.service_uuids], timeout=20
    )
    if dev is None:
        print("logger not found")
        return 1
    print("found", dev.address, dev.name)
    packets = asyncio.Queue()
    async with BleakClient(dev) as client:
        t0 = time.time()
        print("connected, mtu", client.mtu_size)
        st = await client.read_gatt_char(STATUS)
        count, oldest, newest = struct.unpack_from("<III", st, 10)
        print(f"status: records={count} oldest={oldest} newest={newest}")
        await client.write_gatt_char(CLOCK, struct.pack("<IHH", int(time.time()), 1, 0), response=True)
        print("clock written")
        await client.start_notify(STREAM, lambda _c, data: packets.put_nowait(bytes(data)))
        await client.write_gatt_char(REQUEST, request(OP_START, start_seq), response=True)
        rows = 0
        while True:
            try:
                pkt = await asyncio.wait_for(packets.get(), 8)
            except asyncio.TimeoutError:
                print("timed out waiting for a packet")
                return 1
            kind = pkt[0]
            if kind == 1:
                n = pkt[1]
                for i in range(n):
                    seq, ts, sky, amb, mv, flags = struct.unpack_from("<IIhhHH", pkt, 4 + 16 * i)
                    print(f"  seq={seq} t={ts} sky={sky/100:.2f} amb={amb/100:.2f} mV={mv} flags=0x{flags:x}")
                rows += n
                last = struct.unpack_from("<I", pkt, 4 + 16 * (n - 1))[0]
                await client.write_gatt_char(REQUEST, request(OP_ACK, last), response=True)
            elif kind == 2:
                first, last = struct.unpack_from("<II", pkt, 4)
                print(f"  gap {first}-{last}")
                await client.write_gatt_char(REQUEST, request(OP_ACK, last), response=True)
            elif kind == 3:
                sent, newest = struct.unpack_from("<HI", pkt, 2)
                print(f"done: sent={sent} newest={newest} rows={rows}")
                break
        await asyncio.sleep(3)
        print(f"still connected after {time.time() - t0:.1f} s:", client.is_connected)
    return 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main(int(sys.argv[1]) if len(sys.argv) > 1 else 1)))
