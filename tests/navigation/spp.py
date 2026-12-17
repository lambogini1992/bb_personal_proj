#!/usr/bin/python3
# SPDX-License-Identifier: MIT
"""Simulate BlueZ ProfileManager1 and pass stream sockets to the real HUD."""
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

import dbus
import dbus.service
import dbus.mainloop.glib
from gi.repository import GLib

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName("org.bluez", bus)
ctx = GLib.MainContext.default()
phone = dbus.ObjectPath("/org/bluez/hci0/dev_00_00_00_00_00_01")
other = dbus.ObjectPath("/org/bluez/hci0/dev_00_00_00_00_00_02")
profile_if = "org.bluez.Profile1"


class Manager(dbus.service.Object):
    count = 0

    @dbus.service.method("org.bluez.ProfileManager1", in_signature="osa{sv}",
                         out_signature="", sender_keyword="sender")
    def RegisterProfile(self, path, uuid, opts, sender=None):
        assert uuid == "00001101-0000-1000-8000-00805f9b34fb"
        assert opts["Role"] == "server" and opts["Name"] == "WazeHUD"
        assert opts["RequireAuthentication"] and opts["RequireAuthorization"]
        self.sender, self.path = sender, path
        self.profile = dbus.Interface(bus.get_object(sender, path, introspect=False), profile_if)
        self.count += 1


def registered(count):
    deadline = time.monotonic() + 4
    while mgr.count < count:
        assert proc.poll() is None and time.monotonic() < deadline, "SPP registration timed out"
        ctx.iteration(False)
        time.sleep(.005)


def connect(device=phone, profile=None, reject=False):
    client, server = socket.socketpair()
    client.settimeout(2)
    with server:
        try:
            (profile or mgr.profile).NewConnection(device, dbus.types.UnixFd(server.fileno()),
                                                   dbus.Dictionary({}, signature="sv"))
        except dbus.DBusException as e:
            client.close()
            assert reject and e.get_dbus_name() == "org.bluez.Error.Rejected", e
            return
    assert not reject
    return client


def read(stream, expected):
    line = stream.readline(513)
    assert line.endswith(b"\n") and len(line) <= 512, line
    msg = json.loads(line)
    assert msg["t"] == expected and msg["v"] == 1, msg
    return msg


mgr = Manager(bus, "/org/bluez")
with tempfile.TemporaryDirectory() as tmp:
    env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=os.environ["DBUS_SESSION_BUS_ADDRESS"],
               BB_NAV_SETTINGS=str(Path(tmp) / "settings.json"), BB_NAV_FONT="/nonexistent")
    proc = subprocess.Popen([sys.argv[1], "--headless"], env=env, stdout=subprocess.PIPE)
    try:
        registered(1)
        fake = dbus.SessionBus(private=True)
        fake.set_exit_on_disconnect(False)
        impostor = dbus.Interface(fake.get_object(mgr.sender, mgr.path, introspect=False), profile_if)
        connect(profile=impostor, reject=True)
        fake.close()
        connect(dbus.ObjectPath("/org/bluez/hci1/dev_00_00_00_00_00_01"), reject=True)
        with connect() as link, link.makefile("rb") as stream:
            dev = read(stream, "dev")
            assert dev["transport"] == "spp" and dev["want"]["rate"] == 8
            assert "lan" in dev["want"]["fields"] and "device_config" in dev["can"]
            connect(other, reject=True)
            mgr.profile.RequestDisconnection(other)
            link.sendall(b'{"v":1,"t":"hi","sess":2,"caps":["device_config"]}\r\n')
            count = read(stream, "cfg_begin")["count"]
            assert count == 11
            for _ in range(count):
                read(stream, "cfg_item")
            read(stream, "cfg_end")
            frame = '{"v":1,"t":"s","nav":1,"st2":"Phố Huế","ts":7}\n'.encode()
            i = frame.index("ố".encode()) + 1
            link.sendall(frame[:i])
            time.sleep(.05)
            link.sendall(frame[i:] + b'{"v":1,"t":"ping"}\n')
            read(stream, "pong")
            link.sendall(b'{"v":1,"t":"hi","sess":3}\n')
            read(stream, "dev")
            mgr.profile.RequestDisconnection(phone)
            assert stream.read(1) == b""
        with connect(other) as link, link.makefile("rb") as stream:
            read(stream, "dev")
            link.sendall(b'{"v":1,"t":"ping"}\n')
            read(stream, "pong")
        time.sleep(.1)
        mgr.profile.Release()
        registered(2)
        with connect() as link, link.makefile("rb") as stream:
            read(stream, "dev")
    finally:
        proc.terminate()
        log = proc.communicate(timeout=4)[0].decode()
    assert proc.returncode == 0 and "đã nhận 1 bản tin" in log and "Phố Huế" not in log, log
    print("Default SPP, access checks, stream framing, settings, pong, release and reconnect passed.")
