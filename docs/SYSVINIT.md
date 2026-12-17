# SysVinit services, power commands and BusyBox

[Project guides](README.md) · [User accounts and sudo](USER_ACCOUNTS.md) · [USB OTG](USB_OTG.md)

The Yocto image runs SysVinit as PID 1. In `/etc/inittab`, `sysinit`
is the action that runs `/etc/init.d/rcS` early in boot. Use
`/etc/init.d/<service>` to manage a service. The factory Debian
image uses a different init system.

## Inspect the board without changing its state

```sh
cat /proc/1/comm
readlink -f /sbin/init
/sbin/runlevel
grep -E 'sysinit|initdefault|ttyS0|ttyGS0' /etc/inittab
ls -l /etc/rc5.d/
ls -l /sbin/reboot /sbin/poweroff /sbin/telinit
lsblk -o NAME,SIZE,TYPE,MOUNTPOINTS
```

On the checked images, `/sbin/init` points to `init.sysvinit`,
`/sbin/telinit` points to `init` and the default runlevel is 5.
A runlevel report such as `N 5` means there was no previous runlevel
and the current runlevel is 5.

The image includes `lsblk` from `util-linux-lsblk`. Use the mount
points to identify the running root filesystem before working with SD
or eMMC storage.

## Startup order

| Entry | Effect |
| --- | --- |
| `si::sysinit:/etc/init.d/rcS` | Runs early startup tasks such as device setup and module loading. |
| `/etc/init.d/rc 5` | Processes services for the normal runlevel. |
| `S01networking` | Brings up loopback and wired Ethernet. DHCP can take several seconds. |
| `S02dbus-1` | Starts the system message bus. |
| `S09sshd` | Starts OpenSSH and creates missing host keys. |
| `S20bluetooth` | Starts BlueZ. |
| `S98bb-shield` | Attaches and powers the [standalone UART5 radio](SHIELD.md#bluetooth-on-standalone-uart5) on the LCD boot path. Reports framebuffer and radio registration on both shield paths. |
| `S99bb-nav` | Waits in the background for the ILI9486, powered UART5 controller and the selected BlueZ profile or GATT manager before launching the [LVGL HUD](NAVIGATION.md#automatic-startup). |
| `S99bb-usb-gadget` | Loads the composite gadget and assigns the static USB address. |
| `respawn` entries in `/etc/inittab` | Start login sessions, including J1 `ttyS0` and USB `ttyGS0`. |

The [USB getty append](../meta-bb-custom/recipes-core/sysvinit/sysvinit-inittab_%25.bbappend)
adds `115200;ttyGS0` to `SERIAL_CONSOLES`. The login process starts
after the startup scripts have had a chance to create the serial device.

## Service commands

Use only actions implemented by each script. Administrative actions run
on the board as `debian` with `sudo`.

| Service | Commands | Notes |
| --- | --- | --- |
| OpenSSH | `sudo /etc/init.d/sshd status`, `sudo /etc/init.d/sshd start` | Check the configuration with `sudo /usr/sbin/sshd -t` before restarting. |
| USB gadget | `sudo /etc/init.d/bb-usb-gadget start`, `stop` or `restart` | No `status` action. Inspect `ifconfig usb0` and `lsmod`. Use J1 for restart after ejecting the host disk. |
| Shield | `/etc/init.d/bb-shield status`, `sudo /etc/init.d/bb-shield start` or `stop` | The status is nonzero if either device is missing. Stop releases only the UART attachment created by the service. The full overlay uses the kernel driver. |
| BlueZ | `sudo /etc/init.d/bluetooth status`, `sudo /etc/init.d/bluetooth restart` | Check the adapter separately with `sudo bluetoothctl show`. |
| HUD | `sudo /etc/init.d/bb-nav status`, `start`, `stop` or `restart` | Read `/run/bb-nav.log` for the current wait reason. Status exits with 0 when running, 1 while waiting and 3 when stopped. |

For a new service, follow [bb-usb-gadget_1.0.bb](../meta-bb-custom/recipes-support/bb-usb-gadget/bb-usb-gadget_1.0.bb).
It installs an executable script under `${sysconfdir}/init.d`,
inherits `update-rc.d` and sets `INITSCRIPT_NAME` and `INITSCRIPT_PARAMS`.
The gadget uses `defaults 99 01` for late startup and early shutdown.
Add the service package to the image and rebuild the root filesystem.
Verify the generated links in `/etc/rc5.d`, `/etc/rc0.d` and `/etc/rc6.d`.

## Power commands

Save work and eject the host's `BEAGLEUSB` disk first. Choose **one**
command on the board. SSH and USB login sessions will disconnect.

| Action | Normal command | Explicit BusyBox command | SysVinit runlevel |
| --- | --- | --- | --- |
| Power off | `sudo poweroff` | `sudo busybox poweroff` | 0 |
| Restart | `sudo reboot` | `sudo busybox reboot` | 6 |
| Halt | `sudo halt` | `sudo busybox halt` | 0 |

The SysVinit commands are installed under `/sbin`. BusyBox is a separate
multi-call binary. The [BusyBox append](../meta-bb-custom/recipes-core/busybox/busybox_%25.bbappend)
adds [sysv-power.cfg](../meta-bb-custom/recipes-core/busybox/busybox/sysv-power.cfg).

```text
CONFIG_HALT=y
CONFIG_POWEROFF=y
CONFIG_REBOOT=y
CONFIG_FEATURE_CALL_TELINIT=y
CONFIG_TELINIT_PATH="/sbin/telinit"
```

The BusyBox applets ask `telinit` to enter runlevel 0 or 6 so normal
shutdown scripts run. Avoid `-f` during ordinary use. A warm reboot
does not resample the BeagleBone boot switch. See [boot selection](SHIELD.md#choose-the-boot-path).

## Check BusyBox support

```sh
busybox --list | grep -E '^(halt|poweroff|reboot)$'
busybox uptime
busybox df -h
busybox free
busybox ip addr
```

| Symptom | Resolution |
| --- | --- |
| `systemctl: not found` | Use the SysVinit script for the service. Check `/proc/1/comm` if you are unsure which image is running. |
| `sudo reboot` works but `busybox reboot` says applet not found | The standalone tool and BusyBox applet have separate providers. Deploy the rebuilt root filesystem with the fragment above. |
| `poweroff: not found` | Check `/sbin/poweroff` and the shell's `PATH`. Try `sudo /sbin/poweroff` only when ready to shut down. |
| Permission denied | Check `id` and `sudo -l` using the [account guide](USER_ACCOUNTS.md). |
| Missing services after a kernel update | Service scripts, BusyBox and inittab are root filesystem content. Check which root partition is mounted. |

Avoid replacing `/bin/busybox.nosuid` on the live board. Many shell
commands in the minimal image share that binary.
