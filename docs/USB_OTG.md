# USB OTG on the BeagleBone Black

[Project guides](README.md) · [SSH](SSH.md) · [J1 serial console](UART0.md)

The mini-USB port presents three functions to a Linux PC over one data
cable. This is the device side of USB OTG. The AM335x MUSB driver supports
dual role, and the upstream board tree fixes USB0 to `peripheral` and USB1
to `host`. The full-size USB-A port stays available for host peripherals.

| Function | Yocto board | Linux host |
| --- | --- | --- |
| CDC ECM Ethernet | `usb0` at `192.168.7.2/24` | Usually `enx…` at `192.168.7.1/24` |
| CDC ACM console | `/dev/ttyGS0` with a login prompt | Usually `/dev/ttyACM0` |
| USB mass storage | `/var/lib/bb-usb-gadget/disk.img` | 16 MiB FAT volume labelled `BEAGLEUSB` |

## Enable the gadget in Yocto

Both [Kas profiles](PROJECT_SETUP.md#build-an-image) already include the
feature for `core-image-minimal`. These are the steps implemented in
`meta-bb-custom`.

1. The [kernel append](../meta-bb-custom/recipes-kernel/linux/linux-yocto_%25.bbappend)
   adds [usb-gadget.cfg](../meta-bb-custom/recipes-kernel/linux/linux-yocto/usb-gadget.cfg).
   It enables MUSB, the DSPS glue driver, gadget support and modular
   `g_multi`. The chosen configuration uses CDC ECM with RNDIS disabled.
2. The [gadget recipe](../meta-bb-custom/recipes-support/bb-usb-gadget/bb-usb-gadget_1.0.bb)
   creates a 16 MiB FAT backing file with `dosfstools-native`. It explicitly
   installs `kernel-module-g-multi`, `kernel-module-usb-f-ecm` and
   `kernel-module-usb-f-acm`. The [image append](../meta-bb-custom/recipes-core/images/core-image-minimal.bbappend)
   adds `bb-usb-gadget` to the root filesystem.
3. [The SysVinit script](../meta-bb-custom/recipes-support/bb-usb-gadget/files/bb-usb-gadget)
   loads `usb_f_ecm` and `usb_f_acm`, then binds `g_multi` with the backing
   file. It waits up to five seconds for `usb0` before assigning the address.
4. The [inittab append](../meta-bb-custom/recipes-core/sysvinit/sysvinit-inittab_%25.bbappend)
   adds a getty for `ttyGS0`. The [networking append](../meta-bb-custom/recipes-core/init-ifupdown/init-ifupdown_%25.bbappend)
   removes the incompatible `auto /en*=eth` rule.

After changing these files, rebuild the kernel and root filesystem together
with `kas build "$cfg"`. On the host, check the selected image manifest.

```bash
grep -E '^(bb-usb-gadget|kernel-module-(g-multi|usb-f-ecm|usb-f-acm))' \
    "$deploy/core-image-minimal-beaglebone-yocto.rootfs.manifest"
```

## Connect the Linux host

Plug a data-capable cable into the board's mini-USB connector. Identify
the USB network interface on the PC by comparing the output before and
after plugging in. The interface number in `ip link` can change.

```sh
lsusb
ip -br link
ls -l /dev/serial/by-id/
lsblk -o NAME,SIZE,MODEL,LABEL,TRAN,MOUNTPOINTS
```

Set `usb_if` to the current interface name. Replace `HOST_IF` in the first
line. Verify the driver is `cdc_ether` and the USB path is nonempty.

```sh
usb_if=HOST_IF
readlink -f "/sys/class/net/$usb_if/device/driver"
usb_path=$(udevadm info -q property -p "/sys/class/net/$usb_if" | sed -n 's/^ID_PATH=//p')
printf 'USB path %s\n' "$usb_path"
```

### NetworkManager

First check existing profiles. This workstation had several profiles
named `BeagleBone USB`, including two matching the same port. Use the UUID
to avoid selecting the wrong one.

```sh
nmcli -f NAME,UUID,TYPE,DEVICE connection show
profile=EXISTING_UUID
nmcli -f match.path,match.driver,ipv4.addresses,ipv4.never-default connection show uuid "$profile"
```

For an existing profile on the correct port, run
`nmcli connection up uuid "$profile" ifname "$usb_if"`. If you moved
the cable, update only the intended profile before activating it.

```sh
test -n "$usb_path" && nmcli connection modify uuid "$profile" match.path "$usb_path"
nmcli connection up uuid "$profile" ifname "$usb_if"
```

If no suitable profile exists, create one once. Matching the USB path
and driver lets the profile survive a new interface name after reboot.

```sh
if [ -n "$usb_path" ] && [ "$(basename "$(readlink -f "/sys/class/net/$usb_if/device/driver")")" = cdc_ether ]; then
    nmcli connection add type ethernet con-name "BBB Yocto $usb_if" \
        ifname '*' match.path "$usb_path" match.driver cdc_ether \
        connection.autoconnect yes connection.autoconnect-priority 50 \
        ipv4.method manual ipv4.addresses 192.168.7.1/24 \
        ipv4.never-default yes ipv6.method disabled
    nmcli connection up "BBB Yocto $usb_if" ifname "$usb_if"
fi
```

### Temporary configuration without NetworkManager

Run on the host after a reconnect if no network manager configures this link.

```sh
sudo ip link set "$usb_if" up
sudo ip addr replace 192.168.7.1/24 dev "$usb_if"
```

### Verify the route

```sh
ip -br addr show dev "$usb_if"
ip route get 192.168.7.2
ping -c 4 192.168.7.2
```

The route should use the USB interface and source `192.168.7.1`. On the
tested Yocto boot, ping succeeded and TCP port 22 advertised OpenSSH.
For login, follow [SSH access](SSH.md). If another network already uses
this subnet, coordinate a new subnet in the gadget script and host profile.

## Share the PC's internet with Debian on eMMC

Use this procedure for the factory Debian 10 image on the BeagleBone
and Ubuntu with NetworkManager on the PC. Debian also has a second
USB link at `192.168.6.2`. Leave that link alone. The PC needs a working
internet connection, which was Wi-Fi on `wlo1` during testing.

### On the Ubuntu PC

Find the interface that reaches `192.168.7.2` and save its active
connection UUID for rollback. Run the commands in one terminal.

```bash
ip route get 192.168.7.2
usb_if=$(ip -o -4 addr show | awk '$4 == "192.168.7.1/24" {print $2; exit}')
old=$(nmcli -g GENERAL.CON-UUID device show "$usb_if")
printf 'USB interface %s, original profile %s\n' "$usb_if" "$old"
readlink -f "/sys/class/net/$usb_if/device/driver"
```

Check that this is the USB adapter (`rndis_host` on the tested Debian
boot) and the route uses source `192.168.7.1`. Stop if the name or
UUID is empty. On this PC the original connection was `Wired connection 3`.
If `BBB-USB-temporary` is already active, go to the board checks below.
If it exists but is inactive, skip the `connection add` command and
reactivate it with `connection up`. SSH may briefly disconnect.

```bash
shared=BBB-USB-temporary
nmcli connection add type ethernet ifname "$usb_if" con-name "$shared" \
    save no autoconnect no ipv4.method shared ipv4.addresses 192.168.7.1/24 \
    ipv4.never-default yes ipv6.method disabled
nmcli connection up "$shared" ifname "$usb_if"
ip route show default
ping -c 2 192.168.7.2
ssh debian@192.168.7.2
```

NetworkManager's [shared IPv4 mode](https://networkmanager.dev/docs/api/latest/settings-ipv4.html)
provides forwarding, address translation and DNS on the USB interface.
`save no` keeps the new profile temporary. The PC's default route should
still use the internet uplink. Use this on the direct PC-to-board cable.

### On Debian over SSH

Check that `usb0` has `192.168.7.2/24`. On the tested image there was no
default route, and `/etc/resolv.conf` pointed at a missing file under
`/run/connman`. Add a temporary route and create the missing file only
in that case. Leave an existing DNS configuration intact.

```sh
ip -br -4 address show usb0
ip route
if ! ip route show default | grep -q '^default'; then
    sudo ip route add default via 192.168.7.1 dev usb0 metric 700
fi
if [ "$(readlink /etc/resolv.conf)" = /run/connman/resolv.conf ] &&
   [ ! -e /run/connman/resolv.conf ]; then
    printf '%s\n' 'nameserver 192.168.7.1' | sudo tee /run/connman/resolv.conf
fi
ip route get 1.1.1.1
getent ahostsv4 deb.debian.org
curl -4IsS --max-time 15 https://deb.debian.org/ | head -n 1
```

The route should go through `192.168.7.1 dev usb0`. A DNS answer and an
HTTP response confirm outbound access. If TLS fails, check `date -u`
and `timedatectl status`. On the tested board HTTPS worked after the
first time sync. If only APT fails, check the configured mirrors.
Debian 10 is in the [Debian archive](https://www.debian.org/distrib/archive).

### Stop sharing

Remove the route and DNS file only if you created them above. On the
board, check that the file still contains just the single temporary
nameserver. A board reboot also clears these runtime changes.

```sh
sudo ip route del default via 192.168.7.1 dev usb0 metric 700
if [ "$(cat /run/connman/resolv.conf 2>/dev/null)" = 'nameserver 192.168.7.1' ]; then
    sudo rm /run/connman/resolv.conf
fi
exit
```

Back on the PC, restore the original connection. Use the UUID saved
before enabling sharing. If you are starting a new terminal while sharing
is active, recover the settings on this workstation with these commands.
Check the original name first if you have changed profiles.

```bash
nmcli -f NAME,UUID,DEVICE connection show
usb_if=$(nmcli -g connection.interface-name connection show BBB-USB-temporary)
old=$(nmcli -g connection.uuid connection show "Wired connection 3")
```

Verify that `old` identifies the original profile, then stop sharing.

```bash
nmcli connection up uuid "$old" ifname "$usb_if"
nmcli connection delete BBB-USB-temporary
```

## USB serial console

Open the current ACM device on the host and press Enter. Close any other
program already using it. Exit picocom with Ctrl-A, then Ctrl-X.

```sh
picocom --baud 115200 --flow n /dev/ttyACM0
```

This port appears after Linux loads the gadget. Use [UART0](UART0.md)
for SPL and U-Boot output. A getty consumes this serial stream, so stop
using it as a raw application port while login is enabled.

## USB storage

The host can read and write the separate `BEAGLEUSB` volume. Its contents
persist on a writable root filesystem until the image is replaced.
**Never select this small disk as the SD flashing target.** It may be
named `/dev/sda`. Check the model, label and size every time.

Eject the volume on the host before shutdown, unplugging or gadget restart.
Never mount or modify the backing file from the board while the host owns
it. To work on the file locally, eject it and stop the gadget from J1.
Unmount any local filesystem before starting the gadget again.

## Diagnose the board

From a local board console, collect these checks first.

```sh
ls /sys/class/udc
lsmod | grep -E 'g_multi|usb_f_(acm|ecm|mass_storage)'
ls -lh /var/lib/bb-usb-gadget/disk.img
ifconfig usb0
ls -l /dev/ttyGS0
sudo dmesg | grep -Ei 'musb|g_multi|gadget|usb0|ttyGS0'
```

After ejecting the host disk, a restart can be attempted from J1 with
`sudo /etc/init.d/bb-usb-gadget restart`. This drops USB Ethernet, SSH
over USB and the ACM console. If the module stays busy, check for an
open serial device or mounted volume and use a clean reboot if needed.

## Issues and solutions from bring-up

| Symptom | What to check | Fix used or next action |
| --- | --- | --- |
| `udhcpc: no lease, forking to background` | `eth0` requests DHCP at startup. `usb0` uses static addressing. | Check wired Ethernet separately. Wait for the later `S99bb-usb-gadget` startup before testing USB. |
| `ip: SIOCGIFFLAGS: No such device` | BusyBox treated `/en*` as a literal interface. Also check whether `usb0` exists. | Remove the wildcard auto rule with the networking append. Configure `usb0` only after gadget binding. |
| `g_multi` is installed but no USB network or console appears | ECM and ACM can be requested through function aliases absent from the module's dependency list. | Package and load both modules explicitly. Check the backing file and USB device controller. |
| Interface index changed from 8 to 11, or `enx…` changed | Re-enumeration creates a fresh host interface. | Match `cdc_ether` and the physical USB path. Check the selected profile by UUID. |
| Ping fails after reconnect | Check `ip route get 192.168.7.2` and the host IPv4 address. | Activate the matching profile or restore `192.168.7.1/24`. Confirm `usb0` has `192.168.7.2`. |
| Only the FTDI device appears in `lsusb` | FTDI is the separate J1 adapter. | Check the mini-USB cable, power and gadget startup log. |
| ACM enumerates but no login appears | Inspect `grep ttyGS0 /etc/inittab` on the board. | Install the updated root filesystem with the `ttyGS0` getty. |
| A small `BEAGLEBONE` disk and two USB networks appear | The factory eMMC Debian system can expose a different composite device. | Confirm the running OS and root partition using the [boot checks](SD_CARD.md#verify-the-boot-source). |

See the kernel's [multifunction gadget documentation](https://docs.kernel.org/usb/gadget_multi.html)
for the composite driver.
