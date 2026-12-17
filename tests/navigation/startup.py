#!/usr/bin/python3
# SPDX-License-Identifier: MIT
"""Run under dbus-run-session. Exercise the SysV launcher with delayed hardware."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib


class Profiles(dbus.service.Object):
    @dbus.service.method("org.bluez.ProfileManager1", in_signature="osa{sv}", out_signature="")
    def RegisterProfile(self, path, uuid, options):
        pass


class Adapter(dbus.service.Object):
    powered = False
    gatt = False
    checked = False

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="ss", out_signature="v")
    def Get(self, interface, name):
        assert (interface, name) == ("org.bluez.Adapter1", "Powered")
        self.checked = True
        return dbus.Boolean(self.powered)

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature="s", out_signature="a{sv}")
    def GetAll(self, interface):
        assert interface == "org.bluez.GattManager1"
        if not self.gatt:
            raise dbus.exceptions.DBusException("Not ready", name="org.freedesktop.DBus.Error.InvalidArgs")
        return {}


dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
ctx = GLib.MainContext.default()
os.environ["DBUS_SYSTEM_BUS_ADDRESS"] = os.environ["DBUS_SESSION_BUS_ADDRESS"]
src = Path(__file__).resolve().parents[2] / "meta-app/recipes-apps/bb-nav/files"


def exercise(tmp, shell):
    init = tmp / "init"
    launcher = tmp / "wait"
    pid = tmp / "bb-nav.pid"
    log = tmp / "bb-nav.log"
    transport = tmp / "transport"
    shutil.copyfile(src / "transport", transport)
    assert transport.read_text().strip() == "spp"
    program = tmp / "app"
    fb = tmp / "fb"
    hci = tmp / "hci0"
    shutil.copyfile(shutil.which("sleep"), program)
    program.chmod(0o755)
    fb.mkdir()
    (fb / "name").write_text("ili9486drmfb\n")
    (fb / "virtual_size").write_text("480,320\n")
    (fb / "bits_per_pixel").write_text("16\n")
    uart = tmp / "481aa000.serial/bluetooth/hci0"
    uart.mkdir(parents=True)
    # Replace only paths, polling intervals and the final executable.
    init.write_text((src / "bb-nav.init").read_text()
                    .replace("/run/", str(tmp) + "/")
                    .replace("/bin/sh", shell)
                    .replace("/usr/libexec/bb-nav-wait", str(launcher))
                    .replace("/usr/bin/bb-nav", str(program)))
    launcher.write_text((src / "bb-nav-wait").read_text()
                        .replace("/sys/class/graphics/fb0", str(fb))
                        .replace("/sys/class/bluetooth/hci0", str(hci))
                        .replace("/dev/fb0", "/dev/null").replace("/dev/tty2", "/dev/null")
                        .replace("/dev/ttyS5", str(tmp / "missing"))
                        .replace("sleep 2", "sleep 0.05")
                        .replace("/etc/bb-nav/transport", str(transport))
                        .replace('exec /usr/bin/bb-nav "--$transport"', f"exec {program} 60"))
    launcher.chmod(0o755)

    def command(action, expected=0):
        result = subprocess.run([shell, init, action], capture_output=True, text=True, timeout=4)
        assert result.returncode == expected, (action, result, log.read_text())
        return result.stdout

    def wait_for(condition):
        deadline = time.monotonic() + 4
        while not condition():
            assert time.monotonic() < deadline, log.read_text()
            ctx.iteration(False)
            time.sleep(.005)

    def waiting(reason):
        wait_for(lambda: reason in log.read_text())
        assert "waiting" in command("status", 1)

    adapter = Adapter(bus, "/org/bluez/hci0")
    name = None
    profiles = None
    try:
        pid.write_text(f"{os.getpid()}\n")
        command("stop")  # A stale PID must never signal this test process.
        command("start")
        waiting("ILI9486")
        command("stop")
        command("status", 3)
        command("start")
        waiting("ILI9486")
        original = pid.read_text()
        command("start")
        assert pid.read_text() == original
        (fb / "bits_per_pixel").write_text("32\n")
        hci.symlink_to(fb)  # A different adapter must not satisfy the UART5 check.
        waiting("UART5 Bluetooth")
        hci.unlink()
        hci.symlink_to(uart)
        waiting("BlueZ to report")
        name = dbus.service.BusName("org.bluez", bus)
        wait_for(lambda: adapter.checked)
        assert "waiting" in command("status", 1)
        adapter.powered = True
        waiting("SPP profile manager")
        profiles = Profiles(bus, "/org/bluez")
        wait_for(lambda: Path("/proc", original.strip(), "exe").resolve() == program)
        assert "bb-nav --spp" in log.read_text()
        assert "running" in command("status")
        command("start")
        assert pid.read_text() == original
        transport.write_text("ble\n")
        command("restart")
        assert pid.read_text() != original
        waiting("GATT manager")
        adapter.gatt = True
        wait_for(lambda: Path("/proc", pid.read_text().strip(), "exe").resolve() == program)
        assert "bb-nav --ble" in log.read_text()
        command("stop")
        command("status", 3)
        assert not pid.exists()
    finally:
        command("stop")
        adapter.remove_from_connection()
        if profiles:
            profiles.remove_from_connection()
        del name


with tempfile.TemporaryDirectory() as directory:
    tmp = Path(directory)
    shell = "/bin/sh"
    if shutil.which("busybox"):
        (tmp / "sh").symlink_to(shutil.which("busybox"))
        shell = str(tmp / "sh")
    exercise(tmp, shell)
print("SysV startup, display, UART5, adapter power, default SPP, BLE restart and stop passed.")
