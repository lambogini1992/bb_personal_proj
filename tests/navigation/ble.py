#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Exercise a specific real HUD from a second BLE adapter while parked."""
import argparse
import asyncio
import json
from pathlib import Path

from bleak import BleakClient, BleakScanner

SERVICE = "8a7e0001-4d6e-4c48-9a9d-484c504c0001"
TX = "8a7e0002-4d6e-4c48-9a9d-484c504c0001"
RX = "8a7e0003-4d6e-4c48-9a9d-484c504c0001"

CAPS = SERVICE.replace("0001-", "0004-")

async def check(address, name, seconds):
    device = await BleakScanner.find_device_by_filter(
        lambda d, a: d.address.upper() == address.upper() and SERVICE in a.service_uuids,
        timeout=10, service_uuids=[SERVICE])
    if not device:
        raise RuntimeError("Requested HLP advertisement not found")
    print("Found", device, flush=True)
    incoming = asyncio.Queue(maxsize=64)

    def notification(_, payload):
        incoming.put_nowait(bytes(payload))

    async def receive():
        line = b""
        while not line.endswith(b"\n"):
            line += await asyncio.wait_for(incoming.get(), 3)
            assert len(line) <= 512
        return json.loads(line)

    async with BleakClient(device, timeout=35) as link:
        assert link.services.get_service(SERVICE)
        assert "write" in link.services.get_characteristic(TX).properties
        assert "notify" in link.services.get_characteristic(RX).properties
        assert "read" in link.services.get_characteristic(CAPS).properties
        caps=json.loads(await link.read_gatt_char(CAPS))
        assert caps=={"v":1,"caps":{"transport":"ble","maxFrame":512}}
        print("Capabilities verified", flush=True)
        await link.start_notify(RX, notification)
        dev = await receive()
        print("Declaration", dev, flush=True)
        assert dev["t"] == "dev" and "lan" in dev["want"]["fields"]

        async def write(data):
            for i in range(0, len(data), 20):
                await link.write_gatt_char(TX, data[i:i+20], response=True)

        await write(b'{"v":1,"t":"hi","sess":27,"proto":1,"rate":4,"caps":["device_config"]}\r\n')
        await write(b'{"v":1,"t":"ping","ts":123}\n')
        # The HUD publishes the editable settings following hi.
        schema=[await receive() for _ in range(14)]
        assert [msg["t"] for msg in schema if msg["t"]!="pong"] == (
            ["cfg_begin"] + ["cfg_item"]*11 + ["cfg_end"])
        assert any(msg["t"]=="pong" for msg in schema)
        print("Pong received", flush=True)
        state = json.loads(Path(__file__).with_name(name + ".jsonl").read_bytes().splitlines()[-1])
        for n in range(seconds):
            state["ts"] = 20000 + n*1000
            await write(json.dumps(state,ensure_ascii=False,separators=(",",":")).encode() + b"\n")
            print("Test frame", n+1, flush=True)
            await asyncio.sleep(1)
        await write(b'{"v":1,"t":"bye"}\n')
        await link.stop_notify(RX)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("address", help="board address reported by bluetoothctl show")
    cli.add_argument("--fixture", choices=["turn","roundabout","idle-road","traffic","zone","restriction","arrival"], default="turn")
    cli.add_argument("--seconds", type=int, default=5)
    args = cli.parse_args()
    asyncio.run(check(args.address, args.fixture, args.seconds))
