# Prepare and boot a microSD card

[Project guides](README.md) · [Build an image](PROJECT_SETUP.md) · [Shield boot paths](SHIELD.md#choose-the-boot-path)

Run these steps on a Linux host. Choose a single installation method.
All three methods overwrite the selected disk.

| Method | Best use | Root filesystem size |
| --- | --- | --- |
| [Two partitions](#two-partitions) | Use most of a large card and keep the boot files accessible | All space after the 128 MiB boot partition |
| [WIC with bmaptool](#write-the-wic-with-bmaptool) | Write only the mapped blocks of the generated disk image | As defined by WIC |
| [WIC with dd](#write-the-wic-with-dd) | Write the uncompressed disk image directly | As defined by WIC |

The small root partition observed on the 14.9 GiB card came from the WIC
layout. Both WIC methods reproduce that layout. The two-partition script
extracts the root filesystem archive onto a newly formatted ext4 partition.

## Choose the artifacts

```bash
cd /home/pta/Documents/bb_build/yocto_build_kas
deploy=build/tmp/deploy/images/beaglebone-yocto
```

For the shield build, select `deploy=build/tmp-shield/deploy/images/beaglebone-yocto`
instead. Use the same build for the bootloader, kernel, DTB and root filesystem.

| Deploy file | Role |
| --- | --- |
| `MLO` | First-stage SD bootloader, also called SPL |
| `u-boot.img` | SD U-Boot |
| `zImage` | Linux kernel |
| `am335x-boneblack.dtb` | Base hardware description |
| `devicetree/bbshield.dtbo` | Full shield overlay for SD U-Boot |
| `bbshield-boot/boot.scr` and `bbshield-boot/bbshield-lcd.dtb` | LCD-only SD boot through the existing eMMC bootloader |
| `core-image-minimal-beaglebone-yocto.rootfs.tar.bz2` | Root filesystem for extraction to ext4 |
| `core-image-minimal-beaglebone-yocto.rootfs.wic` | Whole-disk image containing the boot and root partitions |
| `core-image-minimal-beaglebone-yocto.rootfs.wic.bmap` | Block map for that specific WIC |

The overlay and LCD-only pair are shield-specific. The standard script
creates `extlinux/extlinux.conf` with the root partition's PARTUUID.

## Identify the card before writing

```sh
lsblk -o NAME,SIZE,MODEL,TRAN,TYPE,LABEL,MOUNTPOINTS
findmnt -no SOURCE /
```

Identify the removable card by comparing the listing before and after
insertion. Unmount all its partitions and disable any swap on it.
Replace `/dev/sdX` below with the verified **whole disk**. Do not use a
partition, the running root disk, onboard eMMC or the small USB gadget
disk. The 16 MiB `BEAGLEUSB` disk can appear as `/dev/sda`.

Device names are local to each machine. The tested board identified
`/dev/mmcblk0` as SD and `/dev/mmcblk1` as eMMC. Verify that mapping
on the board with `grep -H . /sys/block/mmcblk*/device/type`. Never
repartition the card while the board runs from it.

## Two partitions

The script uses `partprobe` to ask the kernel to reread the partition
table. On Ubuntu and Debian, the `parted` package supplies this command.
On the original BeagleBone Debian 10 eMMC image it lives in `/sbin`,
which may be missing from the normal user's PATH. Verify the installation
without touching any disk.

```sh
dpkg-query -W parted
sudo partprobe --version
```

On a supported Debian or Ubuntu host, install it with
`sudo apt install parted`. Debian 10 (Buster) has moved to the
[Debian archive](https://www.debian.org/distrib/archive). The tested
eMMC system uses `parted` and `libparted2` version `3.2-25` for armhf.
It can [share the PC's internet connection](USB_OTG.md#share-the-pcs-internet-with-debian-on-emmc)
over USB. Network access alone does not restore old package mirrors.

The [preparation script](prepare-sdcard.sh) is in the project's `docs/`
directory. On a current shield build, check that both extra boot files
exist before running it.

```bash
ls -lh "$deploy"/bbshield-boot/{boot.scr,bbshield-lcd.dtb}
```

Skip that check for the standard profile. Rebuild older shield images
that predate touchscreen support. The current
[helper](../make-bbshield-lcd-boot.sh) expects the touch node and a
separate eMMC reset pin group. If only the LCD-only pair is missing
from a current build, regenerate it from the matching overlay and base
tree before running the preparation script.

```bash
bash bb_personal_proj/make-bbshield-lcd-boot.sh "$deploy" "$deploy/bbshield-boot"
```

After checking the target disk, run the script once.

```bash
sudo bash bb_personal_proj/docs/prepare-sdcard.sh /dev/sdX "$deploy"
```

It creates a DOS partition table, bootable FAT32 partition and ext4
root partition. It copies `MLO` first, installs the other boot files,
and extracts the rootfs with numeric ownership. Wait for the script to
finish and verify both partitions are unmounted before removing the card.

## Write the WIC with bmaptool

On Debian or Ubuntu install `bmap-tools`. Keep the matching `.wic.bmap`
beside the WIC.

```sh
image="$deploy/core-image-minimal-beaglebone-yocto.rootfs.wic"
sudo bmaptool copy --bmap "$image.bmap" "$image" /dev/sdX
sync
```

## Write the WIC with dd

```sh
image="$deploy/core-image-minimal-beaglebone-yocto.rootfs.wic"
sudo dd if="$image" of=/dev/sdX bs=4M status=progress conv=fsync
sync
```

## Verify the boot source

For a standard board with no shield, try normal power-up. If eMMC
takes precedence, shut down, disconnect all power, hold S2 and restore
power to select SD boot. For the tested shield profile, **leave S2
released and the shield disconnected**. Read the
[hardware checks](SHIELD.md#before-attaching-the-shield) first.

Read the [J1 log](UART0.md) from power-on. The bootloader location,
kernel location and root filesystem can differ. The original eMMC
bootloader ran Debian when the shield card had no compatible boot
entry. It now finds `/boot.scr` on SD and starts the LCD-only Yocto path.

On the board, verify the running kernel and root filesystem.

```sh
uname -r
cat /proc/device-tree/model && echo
cat /proc/cmdline
grep ' / ' /proc/mounts
df -h /
```

The successful SD boot showed `6.6.162-yocto-standard`, the kernel
message `EXT4-fs (mmcblk0p2)` and a Poky login. The previous Debian
boot used `4.19.94-ti-r42` and `/dev/mmcblk1p1`. Treat these as examples
from this board. The PARTUUID can change after repartitioning.
