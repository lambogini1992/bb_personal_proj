#!/usr/bin/env bash
set -euo pipefail

usage() {
    echo "Usage: sudo bash $0 /dev/DEVICE DEPLOY_DIR" >&2
    echo "Example: sudo bash $0 /dev/sdX build/tmp/deploy/images/beaglebone-yocto" >&2
    exit 1
}

[[ $# -eq 2 ]] || usage
[[ $EUID -eq 0 ]] || { echo "Run as root with sudo." >&2; exit 1; }
device=$(readlink -f -- "$1")
deploy=$(readlink -f -- "$2")
[[ -b "$device" && $(lsblk -dnro TYPE "$device") == disk ]] || {
    echo "Specify a whole-disk block device." >&2; exit 1;
}
[[ -d "$deploy" ]] || { echo "Deploy directory not found." >&2; exit 1; }
for cmd in grep lsblk mountpoint sfdisk partprobe udevadm mkfs.vfat mkfs.ext4 blkid tar mount umount; do
    command -v "$cmd" >/dev/null || { echo "Missing command: $cmd" >&2; exit 1; }
done

# Never repartition an on-board eMMC or the small USB gadget disk.
if [[ $device == /dev/mmcblk* && $(cat "/sys/class/block/${device##*/}/device/type") != SD ]]; then
    echo "Refusing non-SD MMC device: $device" >&2
    exit 1
fi
device_bytes=$(lsblk -bdnro SIZE "$device")
if (( device_bytes <= 129 * 1024 * 1024 )); then
    echo "Device too small for the SD boot and root partitions: $device" >&2
    exit 1
fi

boot_files=(MLO u-boot.img zImage am335x-boneblack.dtb)
overlay=devicetree/bbshield.dtbo
shield_boot=
# Check the boot command before erasing the card, even for copied deploy trees.
if [[ -f "$deploy/u-boot.img" ]] && grep -aFq 'bootcmd=run bbshield;' "$deploy/u-boot.img"; then
    boot_files+=("$overlay")
    shield_boot="$deploy/bbshield-boot"
elif [[ -e "$deploy/$overlay" ]]; then
    echo "Shield overlay found without matching shield U-Boot." >&2
    exit 1
fi
for file in "${boot_files[@]}" core-image-minimal-beaglebone-yocto.rootfs.tar.bz2; do
    [[ -s "$deploy/$file" ]] || { echo "Missing build artifact: $deploy/$file" >&2; exit 1; }
done
if [[ -f "$deploy/$overlay" ]] && command -v fdtoverlay >/dev/null; then
    fdtoverlay -i "$deploy/am335x-boneblack.dtb" -o /dev/null "$deploy/$overlay"
fi
tar -tjf "$deploy/core-image-minimal-beaglebone-yocto.rootfs.tar.bz2" >/dev/null

# MOUNTPOINT is also available on Debian 10. Include child devices and swap.
mounts=$(lsblk -nrpo MOUNTPOINT "$device")
if [[ $mounts =~ [^[:space:]] ]]; then
    echo "The disk has mounted partitions or active swap. Unmount/deactivate them first." >&2
    exit 1
fi

mountdir=$(mktemp -d)
mkdir "$mountdir/boot" "$mountdir/root"
cleanup() {
    mountpoint -q "$mountdir/root" && umount "$mountdir/root" || :
    mountpoint -q "$mountdir/boot" && umount "$mountdir/boot" || :
    if [[ -d "$mountdir/generated" ]]; then
        rm -r -- "$mountdir/generated"
    fi
    rmdir "$mountdir/root" "$mountdir/boot" "$mountdir" 2>/dev/null || :
}
trap cleanup EXIT

# The 2019 Debian U-Boot in eMMC scans the SD FAT partition for /boot.scr.
# Build the LCD-only fallback before partitioning older deploy directories.
if [[ -n $shield_boot ]]; then
    if [[ ! -s "$shield_boot/boot.scr" || ! -s "$shield_boot/bbshield-lcd.dtb" ]]; then
        shield_boot="$mountdir/generated"
        bash "$(dirname "$(readlink -f -- "$0")")/make-bbshield-lcd-boot.sh" "$deploy" "$shield_boot"
    fi
    grep -aFq 'bbshield-lcd.dtb' "$shield_boot/boot.scr" &&
        grep -aFq 'SPI LCD (SD, Bluetooth disabled)' "$shield_boot/bbshield-lcd.dtb" || {
        echo "Invalid LCD-only boot files. Rebuild the shield image." >&2
        exit 1
    }
fi

lsblk -o NAME,SIZE,MODEL,TRAN,TYPE,MOUNTPOINT "$device"
echo "ALL DATA on $device will be erased. Verify that this is your SD card."

printf 'label: dos\n\nstart=1MiB, size=128MiB, type=c, bootable\ntype=83\n' | sfdisk "$device"
partprobe "$device"
udevadm settle
case "$device" in *[0-9]) prefix="${device}p" ;; *) prefix="$device" ;; esac
bootpart="${prefix}1"
rootpart="${prefix}2"
[[ -b "$bootpart" && -b "$rootpart" ]] || { echo "Partition devices did not appear." >&2; exit 1; }
mkfs.vfat -F 32 -n BOOT "$bootpart"
mkfs.ext4 -F -L rootfs "$rootpart"
rootuuid=$(blkid -s PARTUUID -o value "$rootpart")
[[ -n "$rootuuid" ]] || { echo "Could not determine root PARTUUID." >&2; exit 1; }

mount "$bootpart" "$mountdir/boot"
mount "$rootpart" "$mountdir/root"
for file in "${boot_files[@]}"; do
    cp -L "$deploy/$file" "$mountdir/boot/${file##*/}"
done
if [[ -n $shield_boot ]]; then
    # Preserve the SD U-Boot overlay path, and support the eMMC loader too.
    cp -L "$shield_boot/bbshield-lcd.dtb" "$shield_boot/boot.scr" "$mountdir/boot/"
    echo "LCD-only boot via eMMC U-Boot is ready. Leave S2 released."
else
    mkdir -p "$mountdir/boot/extlinux"
    printf 'DEFAULT yocto\nTIMEOUT 20\nLABEL yocto\n  KERNEL /zImage\n  FDT /am335x-boneblack.dtb\n  APPEND console=ttyS0,115200 root=PARTUUID=%s rootwait rw\n' "$rootuuid" > "$mountdir/boot/extlinux/extlinux.conf"
fi
tar --numeric-owner -xpf "$deploy/core-image-minimal-beaglebone-yocto.rootfs.tar.bz2" -C "$mountdir/root"
sync
echo "SD card prepared. Boot partition: $bootpart; root partition: $rootpart."
