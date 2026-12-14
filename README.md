# BeagleBone Black with Yocto and Kas

This project builds `core-image-minimal` for BeagleBone Black using the Yocto
Project reference BSP in Poky. The Kas configuration selects Yocto 5.0
Scarthgap, `MACHINE = "beaglebone-yocto"`, and the `poky` distribution. It
pins Poky to a commit and uses its `meta`, `meta-poky`, and `meta-yocto-bsp`
layers. The reference BSP selects `linux-yocto` and U-Boot.

For the 3.5-inch Waveshare display and CYW43012 board, see the
[shield bring-up guide](SHIELD.md) **before mounting the shield**.
That build loads `bbshield.dtbo` from microSD to reserve pins shared with HDMI and eMMC.

## Prepare the host

Use a supported Linux host with at least 90 GB free disk space and 8 GB RAM.
On Ubuntu or Debian, install the packages listed in the
[Scarthgap system requirements](https://docs.yoctoproject.org/scarthgap/ref-manual/system-requirements.html):

```sh
sudo apt update
sudo apt install -y build-essential chrpath cpio debianutils diffstat file gawk gcc git \
  iputils-ping libacl1 liblz4-tool locales python3 python3-git python3-jinja2 \
  python3-pexpect python3-pip python3-subunit socat texinfo unzip wget xz-utils zstd pipx
locale -a | grep -i '^en_US\.utf8$'
```

If the locale is missing, run `sudo dpkg-reconfigure locales` and enable
`en_US.UTF-8`. Install Kas in an isolated environment:

```sh
pipx ensurepath
pipx install kas
```

Open a new shell if `kas` is not yet on `PATH`.

## Build

Run Kas from the directory containing `bb_personal_proj` so it can find the local layer.

```sh
cd /home/pta/Documents/bb_build/yocto_build_kas
kas build bb_personal_proj/kas/kas-beaglebone-black.yml
```

Kas checks out Poky under `layers/` and creates `build/`. The first build
downloads and compiles many components. The SD-card image is generated under
`build/tmp/deploy/images/beaglebone-yocto/` as a `.wic` file, with a matching
`.wic.bmap` file. List the available files with:

```sh
ls -lh build/tmp/deploy/images/beaglebone-yocto/core-image-minimal-beaglebone-yocto*.wic*
```

To build another target or inspect the environment:

```sh
kas build bb_personal_proj/kas/kas-beaglebone-black.yml -t core-image-base
kas shell bb_personal_proj/kas/kas-beaglebone-black.yml -c 'bitbake-layers show-layers'
```

Keep the pinned Poky commit under version control. Update it deliberately and
validate the resulting build and boot before using a new revision.

## Write the SD card

Identify the microSD card using `lsblk -o NAME,SIZE,MODEL,TRAN,MOUNTPOINTS`.
Unmount its mounted partitions first. Select the whole-disk device, such as
`/dev/sdX`, and verify it carefully: writing the image erases that device.

Check the model and capacity each time. The 16 MiB `File-Stor Gadget`
(`BEAGLEUSB`) can also appear as `/dev/sda`. Never select it for SD flashing.

```sh
sudo apt install -y bmap-tools
cd /home/pta/Documents/bb_build/yocto_build_kas/build/tmp/deploy/images/beaglebone-yocto
ls -lh core-image-minimal-beaglebone-yocto*.wic
# Replace IMAGE.wic with the chosen file and /dev/sdX with the card device.
sudo bmaptool copy IMAGE.wic /dev/sdX
sync
```

Alternatively, write the uncompressed `.wic` image with `dd`:

```sh
# Replace IMAGE.wic with the chosen file and /dev/sdX with the card device.
sudo dd if=IMAGE.wic of=/dev/sdX bs=4M status=progress conv=fsync
sync
```

Use the whole-card device for either command, and verify it before writing.

Insert the card and power the board. If it boots the existing eMMC system, hold
the board's boot button while applying power to select the SD card.
Configure accounts, credentials, and services in a project layer before
deploying the image.

## UART0 debug console

With power off, connect a **3.3 V TTL** adapter to the
[J1 serial header](https://docs.beagleboard.org/boards/beaglebone/black/ch07.html).
The white dot marks pin 1. Leave the adapter's power wire disconnected.

| BeagleBone Black | USB serial adapter |
| --- | --- |
| J1 pin 1 (GND) | GND |
| J1 pin 4 (UART0 RX) | TXD |
| J1 pin 5 (UART0 TX) | RXD |

Close other serial terminals, including Minicom. Open just one terminal
at 115200 baud, 8N1, with flow control and local echo disabled.

```sh
picocom --baud 115200 --databits 8 --parity n --stopbits 1 --flow n /dev/ttyUSB0
```

Power on the board. At the `ttyS0` login prompt, type a single letter.
It should appear once. Erase it with Backspace. Exit picocom with Ctrl-A,
then Ctrl-X.

Boot messages only confirm the board's TX path. If typing has no effect
or the board repeats its own output, check the ground and the two signal
wires. Keep J1 pin 4 driven by the adapter's TXD during normal use.
On the [Rev C schematic, sheet 4](https://www.ti.com/lit/df/tidry57/tidry57.pdf#page=8),
buffer U15 separates J1 pin 4 from the processor's RX pull-up. An open
pin 4 can therefore behave differently from a connected, idle TXD.

To isolate an RX fault, disconnect the adapter from J1 and keep its USB
plug connected to the host. Join the adapter's TXD and RXD at the ends of
the two wires and type in picocom. Each character should appear once.
If nothing appears, repeat with a short jumper directly at the adapter.
If only the direct test passes, replace the wires. If both tests fail,
try another 3.3 V TTL adapter. Remove the jumper before reconnecting J1.

## Customization

The `meta-bb-custom` layer is included by Kas. Add project-specific image,
kernel and U-Boot changes there rather than editing the managed Poky checkout.

## Onboard user LEDs

The reference device tree already assigns USR0 to heartbeat, USR1 to `mmc0`,
USR2 to CPU activity, and USR3 to `mmc1`. The custom layer enables the GPIO
LED driver and kernel triggers needed for these defaults. MMC LEDs blink only
when their corresponding controller is active. Rebuild the image and install
the new kernel and device tree on the SD card before testing.

Check the available LEDs and their active triggers on the board:

```sh
ls /sys/class/leds
for led in /sys/class/leds/beaglebone:green:*; do
    echo "$led: $(cat "$led/trigger")"
done
```

## USB network and disk

The mini-USB connector uses the reference device tree's peripheral mode. The
custom layer installs an automatically started composite gadget with CDC ECM
Ethernet, a USB mass-storage disk and a serial port. The full-size USB-A port
remains a host port. The USB link uses static IPv4 addressing and CDC ECM.

Rebuild and flash the image, then connect the mini-USB port to the host with a
data-capable cable. The board assigns `192.168.7.2/24` to `usb0`. On Linux,
use `ip -br link` to identify the new interface. Its numeric index changes
after a USB reset, and the `enx...` name can change when the board reboots.

On a NetworkManager host, create the following profile once for the USB port
you use with this board. Skip creation if `BeagleBone USB` already exists.
Replace `HOST_IF` with the current interface name. Confirm that the driver
is `cdc_ether` and the path is nonempty before creating the profile.

```sh
usb_if=HOST_IF
udevadm info -q property -p "/sys/class/net/$usb_if" | grep -E '^ID_(PATH|NET_DRIVER)='
usb_path=$(udevadm info -q property -p "/sys/class/net/$usb_if" | sed -n 's/^ID_PATH=//p')
test -n "$usb_path" && nmcli connection add type ethernet con-name "BeagleBone USB" \
  ifname '*' match.path "$usb_path" match.driver cdc_ether \
  connection.autoconnect yes connection.autoconnect-priority 50 \
  ipv4.method manual ipv4.addresses 192.168.7.1/24 ipv4.never-default yes ipv6.method disabled
nmcli connection up "BeagleBone USB" ifname "$usb_if"
ip route get 192.168.7.2
ping -c 4 192.168.7.2
```

If you move the cable to another port, repeat the interface and path lookup,
then run `nmcli connection modify "BeagleBone USB" match.path "$usb_path"`
and activate the profile again. On hosts without NetworkManager, use these
temporary settings after each reconnect, replacing `HOST_IF` as above.

```sh
sudo ip addr replace 192.168.7.1/24 dev HOST_IF
sudo ip link set HOST_IF up
ip route get 192.168.7.2
ping -I HOST_IF -c 4 192.168.7.2
```

The route should use the USB interface with source `192.168.7.1`. If only the
FTDI adapter appears in `lsusb`, check the separate mini-USB data cable and
the board's gadget startup log. The `udhcpc` lease request is for wired
`eth0`. USB networking uses a static address and works without a DHCP lease.

### Login and SSH

The [image recipe](meta-bb-custom/recipes-core/images/core-image-minimal.bbappend)
enables OpenSSH and adds `debian` to the `sudo` group. The root account
is locked by default. This build host stores the generated password in
`~/.config/bb-yocto/debian-password`. Read it locally with
`cat ~/.config/bb-yocto/debian-password`.

The Yocto image uses its own password even though the eMMC Debian image
also has a user named `debian`. To log in from this build host with the
generated password, use the saved file directly.

```sh
sshpass -f "$HOME/.config/bb-yocto/debian-password" ssh debian@192.168.7.2
```

Only the password hash goes into the local, Git-ignored file
`meta-bb-custom/conf/bb-debian-password.inc`. On a fresh checkout the account
is locked until you supply a hash. To choose your own password, run these
commands from `bb_personal_proj` before building. OpenSSL prompts for the
password. This replaces the hash and leaves any saved password file unchanged.

```sh
(
    umask 077
    hash=$(openssl passwd -6) || exit 1
    printf 'BB_DEBIAN_PASSWORD_HASH = "%s"\n' "$(printf '%s' "$hash" | sed 's/\$/\\$/g')" \
        > meta-bb-custom/conf/bb-debian-password.inc
)
```

After installing the rebuilt root filesystem, connect with
`ssh debian@192.168.7.2` or use either serial console. Run `passwd` on the
board to change the password for that installation.

### Run commands as root

After installing the rebuilt root filesystem, log in as `debian` and run
the following on the board.

```sh
sudo -k
sudo id -u
```

Enter the current `debian` password when prompted. The command should print
`0`. The [sudo policy](meta-bb-custom/recipes-extended/sudo/sudo_%25.bbappend)
allows members of the `sudo` group to run any command as root.

### Power commands and BusyBox

Eject the `BEAGLEUSB` disk on the host before shutting down or restarting
the board. Then run **one** of the following commands on the board as
`debian`. Both actions disconnect SSH and the USB console.

| Action | SysVinit command | BusyBox equivalent |
| --- | --- | --- |
| Power off | `sudo poweroff` | `sudo busybox poweroff` |
| Restart | `sudo reboot` | `sudo busybox reboot` |

The [BusyBox configuration](meta-bb-custom/recipes-core/busybox/busybox/sysv-power.cfg)
enables `halt`, `poweroff` and `reboot`. BusyBox calls `/sbin/telinit` to
run the normal SysVinit shutdown scripts. Both `busybox halt` and
`busybox poweroff` select runlevel 0. Reboot selects runlevel 6.
Avoid `-f` because it bypasses those scripts.

To list the available BusyBox commands and check the board without
changing its power state, run the following commands.

```sh
busybox --list
busybox uptime
busybox df -h
busybox free
busybox ip addr
```

### USB login console

After installing the rebuilt root filesystem, connect the mini-USB data
cable. On the host, open the USB serial port and press Enter.

```sh
picocom --baud 115200 --flow n /dev/ttyACM0
```

The [SysVinit configuration](meta-bb-custom/recipes-core/sysvinit/sysvinit-inittab_%25.bbappend)
starts a login prompt on the board's `ttyGS0` after the USB gadget loads.
Log in as `debian`. This console is independent of J1 (`ttyS0`), which
still carries U-Boot and kernel messages. If the host assigns a different
port number, check `ls -l /dev/serial/by-id/`.

### USB storage

The host should also discover a 16 MiB FAT disk.
The disk is backed by `/var/lib/bb-usb-gadget/disk.img` on the board and is
independent of its root filesystem. Do not mount or modify that file on the
board while it is exported to a host; eject it on the host and stop the gadget
first. The host's writes persist in the image file on a writable root filesystem.

On the board, use `dmesg`, `ls /sys/class/udc`, `ifconfig usb0`, and
`/etc/init.d/bb-usb-gadget restart` to diagnose the gadget. A separate UART
console is useful during bring-up. This configuration uses static addressing;
adjust the init script if the host's network overlaps `192.168.7.0/24`.

See the [Kas configuration documentation](https://kas.readthedocs.io/en/latest/userguide/project-configuration.html)
and [Yocto reference BSP documentation](https://docs.yoctoproject.org/scarthgap/bsp-guide/bsp.html).
