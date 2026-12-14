# BeagleBone Black with Yocto and Kas

This project builds `core-image-minimal` for BeagleBone Black using the Yocto
Project reference BSP in Poky. The Kas configuration selects Yocto 5.0
Scarthgap, `MACHINE = "beaglebone-yocto"`, and the `poky` distribution. It
pins Poky to a commit and uses its `meta`, `meta-poky`, and `meta-yocto-bsp`
layers. The reference BSP selects `linux-yocto` and U-Boot.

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
the board's boot button while applying power to select the SD card. Connect a
3.3 V TTL serial adapter to the debug header and use 115200 baud, 8N1. For
example, after installing `picocom`, run `picocom -b 115200 /dev/ttyUSB0`.
Configure accounts, credentials, and services in a project layer before
deploying the image.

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

The BeagleBone image enables OpenSSH through `IMAGE_FEATURES` in
[`core-image-minimal.bbappend`](meta-bb-custom/recipes-core/images/core-image-minimal.bbappend).
After installing the rebuilt rootfs, check the server with `nc -vz 192.168.7.2 22`.
To log in, provision a user and its SSH public key in the image, then run
`ssh USER@192.168.7.2` with that username. The OpenSSH feature alone does
not create a login account or authorize a key.

The host should also discover a 16 MiB FAT disk and a serial device (usually
`/dev/ttyACM0`). The serial port is a data channel, not a login console.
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
