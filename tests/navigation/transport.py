#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run with dbus-run-session. Fake only BlueZ and the video memory."""
import json
import os
from pathlib import Path
import subprocess
import socket
import struct
import tempfile
import uuid
import sys
import time
import dbus
import dbus.service
import dbus.mainloop.glib
from gi.repository import GLib

dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName("org.bluez", bus)
ctx = GLib.MainContext.default()
service = "8a7e0001-4d6e-4c48-9a9d-484c504c0001"
chr_if = "org.bluez.GattCharacteristic1"
props = "org.freedesktop.DBus.Properties"
phone = dbus.ObjectPath("/org/bluez/hci0/dev_AA_BB_CC_DD_EE_FF")
received = bytearray()


def wait(condition, limit=3):
    deadline = time.monotonic()+limit
    while not condition():
        assert proc.poll() is None and time.monotonic()<deadline, "D-Bus timeout"
        ctx.iteration(False)
        time.sleep(.002)


def notification(iface, values, invalid):
    if iface == chr_if and "Value" in values:
        assert 0 < len(values["Value"]) <= 20
        received.extend(values["Value"])


def read():
    wait(lambda: b"\n" in received)
    data, _, rest = received.partition(b"\n")
    received[:] = rest
    return json.loads(data)


class Manager(dbus.service.Object):
    ready = False

    @dbus.service.method("org.bluez.GattManager1", in_signature="oa{sv}",
                         out_signature="", sender_keyword="sender")
    def RegisterApplication(self, root, options, sender=None):
        obj = bus.get_object(sender,root,introspect=False)
        tree = dbus.Interface(obj,"org.freedesktop.DBus.ObjectManager").GetManagedObjects()
        for path, entries in tree.items():
            if chr_if not in entries:
                assert entries["org.bluez.GattService1"]["UUID"] == service
                continue
            fields = entries[chr_if]
            obj = dbus.Interface(bus.get_object(sender,path,introspect=False),chr_if)
            if fields["UUID"] == service.replace("0001-","0002-"):
                assert fields["Flags"] == ["write"]
                self.tx = obj
            elif fields["UUID"] == service.replace("0001-","0004-"):
                assert fields["Flags"] == ["read"]
                self.caps = obj
            else:
                assert fields["UUID"] == service.replace("0001-","0003-")
                assert fields["Flags"] == ["notify"]
                self.rx = obj
                bus.add_signal_receiver(notification,"PropertiesChanged",props,path=path)

        self.ready = True


def mgmt_reply(op, data):
    hdr=struct.pack("<HHH",1,0,len(data)+3)
    ctl.send(hdr+struct.pack("<HB",op,0)+data)


def advertising():
    assert ctl.recv(100)==struct.pack("<HHH",0x3d,0,0)
    mgmt_reply(0x3d,struct.pack("<IBBBBB",1,31,31,5,1,5))
    packet=ctl.recv(100)
    assert packet[:6]==struct.pack("<HHH",0x3e,0,41)
    assert packet[6:17]==struct.pack("<BIHHBB",1,1,0,0,30,0)
    assert packet[17:]==bytes([2,1,6,8,9])+b"WazeHUD"+bytes([17,7])+uuid.UUID(service).bytes[::-1]
    mgmt_reply(0x3e,bytes([1]))


def write(data, width=20):
    for n in range(0,len(data),width):
        manager.tx.WriteValue(dbus.ByteArray(data[n:n+width]),
                              dbus.Dictionary({"device":phone}, signature="sv"))


def frame(**values):
    return (json.dumps({"v":1, "t":"s", "nav":1, **values},ensure_ascii=False)+"\n").encode()


manager = Manager(bus,"/org/bluez/hci0")
env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=os.environ["DBUS_SESSION_BUS_ADDRESS"])
tmp=tempfile.TemporaryDirectory()
settings=Path(tmp.name)/"settings.json"
ctl,app=socket.socketpair(socket.AF_UNIX,socket.SOCK_SEQPACKET)
ctl.settimeout(2)
env.update(MOCK_MGMT=str(app.fileno()),BB_NAV_SETTINGS=str(settings))
proc = subprocess.Popen(sys.argv[1:],env=env,stdout=subprocess.PIPE,pass_fds=(app.fileno(),))
app.close()
try:
    wait(lambda: manager.ready)
    advertising()
    # Simulate the kernel removing the advertising instance.
    ctl.send(struct.pack("<HHHB",0x24,0,1,1))
    advertising()
    opts=dbus.Dictionary({"device":phone},signature="sv")
    caps=bytes(manager.caps.ReadValue(opts))
    assert json.loads(caps)=={"v":1,"caps":{"transport":"ble","maxFrame":512}}
    opts["offset"]=dbus.UInt16(22)
    assert bytes(manager.caps.ReadValue(opts))==caps[22:]
    del opts["offset"]
    for mtu in (23,247):
        opts["mtu"]=dbus.UInt16(mtu)
        fd,size=manager.rx.AcquireNotify(opts)
        assert size==mtu
        with socket.socket(fileno=fd.take()) as sock:
            sock.settimeout(1)

            def packet():
                raw=b""
                while not raw.endswith(b"\n"):
                    part=sock.recv(513)
                    assert 0<len(part)<=mtu-3
                    raw+=part
                    if not raw.endswith(b"\n"):
                        assert len(part)==mtu-3
                return json.loads(raw)
            dev=packet()
            assert "device_config" in dev["can"] and dev["disp"]==dict(w=480,h=320,color=1)
            assert dev["name"]=="WazeHUD" and dev["transport"]=="ble"
            assert {"lan","eta","alrs","avg","trn2","rm","alrM","alrS"}.issubset(dev["want"]["fields"])
            write(b'{"v":1,"t":"hi","sess":123}\n',mtu-3)
            write(b'{"v":1,"t":"ping"}\n')
            assert packet()["t"]=="pong"  # No settings until the app opts in
            write(b'{"v":1,"t":"hi","sess":123,"caps":["device_config"]}\n',mtu-3)
            begin=packet()
            assert begin["t"]=="cfg_begin" and begin["count"]==11
            fields=[packet() for _ in range(begin["count"])]
            assert {"mirror_hud","rotate_display","fixed_brightness","offset_y",
                    "overspeed_offset","invert_color"} <= {f["id"] for f in fields}
            assert packet()["t"]=="cfg_end"
            assert all(f["t"]=="cfg_item" for f in fields)
            if mtu==247:
                def send(t,**kw):
                    write((json.dumps(dict(v=1,t=t,tx=8,**kw))+"\n").encode(),244)
                send("cfg_set_begin",rev=1,count=len(fields))
                send("cfg_set",id="brightness",value=400)
                assert packet()["ok"] is False and not settings.exists()
                send("cfg_set_begin",rev=1,count=len(fields))
                for f in fields:
                    send("cfg_set",id=str(f["id"]),value=85 if f["id"]=="brightness" else f["value"])
                send("cfg_set_commit")
                assert packet()["ok"] is True and json.loads(settings.read_text())["brightness"]==85
            write(b'{"v":1,"t":"ping"}\n')
            assert packet()["t"]=="pong"
        time.sleep(.06)
    manager.rx.StartNotify()
    hello = read()
    assert hello["t"]=="dev" and hello["want"]["rate"]==4 and "lan" in hello["want"]["fields"]
    write(b'{"v":1,"t":"hi","sess":1,"caps":["device_config"]}\r\n{"v":1,"t":"ping"}\n', 13)
    kinds=[read()["t"] for _ in range(14)]
    assert kinds[:2]==["cfg_begin","pong"]
    assert kinds[2:]==["cfg_item"]*11+["cfg_end"]
    write(b"x"*512+b"\n{bad}\n"+frame(spd=41,ts=99,st2="Phố Huế",lan=[[5,4]]), 7)
    time.sleep(.12)
    write(frame(spd=55,ts=98))
    time.sleep(.1)
    write(b'{"v":1,"t":"hi","sess":2}\n')
    assert read()["t"]=="dev"
    write(frame(spd=0,ts=1,lan=[[1,4]]))
    time.sleep(3.25)
    write(frame(spd=30,ts=2,lan=[]))
    time.sleep(.15)
    manager.rx.StopNotify()
    time.sleep(.1)
finally:
    proc.terminate()
    output = proc.communicate(timeout=5)[0].decode()
assert proc.returncode==0, output
assert ctl.recv(100)==struct.pack("<HHHB",0x3f,0,1,1)
tmp.cleanup()
if "--headless" in sys.argv:
    assert "đang quảng bá WazeHUD" in output and "đã nhận hi" in output, output
    assert "MTU 247" in output and "mất tín hiệu" in output, output
    assert "kết thúc, 3 bản tin dữ liệu" in output and "Phố Huế" not in output, output
else:
    assert "41/1/Phố Huế" in output and "55/" not in output, output
    assert "0/0/" in output and "Mất tín hiệu" in output and "30/0/" in output, output
print("Primary advertising, capabilities, MTU 23/247, config, handshake, fragmentation, resync, lanes, ordering, timeout and recovery passed.")
