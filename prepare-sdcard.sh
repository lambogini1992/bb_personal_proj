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
for cmd in lsblk findmnt sfdisk partprobe udevadm mkfs.vfat mkfs.ext4 blkid tar mount umount; do
    command -v "$cmd" >/dev/null || { echo "Missing command: $cmd" >&2; exit 1; }
done

for file in MLO u-boot.img zImage am335x-boneblack.dtb core-image-minimal-beaglebone-yocto.rootfs.tar.bz2; do
    [[ -f "$deploy/$file" ]] || { echo "Missing build artifact: $deploy/$file" >&2; exit 1; }
done
tar -tjf "$deploy/core-image-minimal-beaglebone-yocto.rootfs.tar.bz2" >/dev/null

if lsblk -nrpo MOUNTPOINTS "$device" | grep -q '[^[:space:]]'; then
    echo "The disk has mounted partitions or active swap. Unmount/deactivate them first." >&2
    exit 1
fi

lsblk -o NAME,SIZE,MODEL,TRAN,TYPE,MOUNTPOINTS "$device"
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

mountdir=$(mktemp -d)
mkdir "$mountdir/boot" "$mountdir/root"
cleanup() {
    mountpoint -q "$mountdir/root" && umount "$mountdir/root" || :
    mountpoint -q "$mountdir/boot" && umount "$mountdir/boot" || :
    rmdir "$mountdir/root" "$mountdir/boot" "$mountdir" 2>/dev/null || :
}
trap cleanup EXIT
mount "$bootpart" "$mountdir/boot"
mount "$rootpart" "$mountdir/root"
cp -L "$deploy/MLO" "$mountdir/boot/MLO"
cp -L "$deploy/u-boot.img" "$mountdir/boot/u-boot.img"
cp -L "$deploy/zImage" "$mountdir/boot/zImage"
cp -L "$deploy/am335x-boneblack.dtb" "$mountdir/boot/am335x-boneblack.dtb"
mkdir -p "$mountdir/boot/extlinux"
printf 'DEFAULT yocto\nTIMEOUT 20\nLABEL yocto\n  KERNEL /zImage\n  FDT /am335x-boneblack.dtb\n  APPEND console=ttyS0,115200 root=PARTUUID=%s rootwait rw\n' "$rootuuid" > "$mountdir/boot/extlinux/extlinux.conf"
tar --numeric-owner -xpf "$deploy/core-image-minimal-beaglebone-yocto.rootfs.tar.bz2" -C "$mountdir/root"
sync
echo "SD card prepared. Boot partition: $bootpart; root partition: $rootpart."
