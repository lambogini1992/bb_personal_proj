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

Run from the project directory so Kas uses it as the working directory:

```sh
cd /home/pta/Documents/bb_build/yocto_build_kas/bb_personal_proj
kas build kas/kas-beaglebone-black.yml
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
kas build kas/kas-beaglebone-black.yml -t core-image-base
kas shell kas/kas-beaglebone-black.yml -c 'bitbake-layers show-layers'
```

Keep the pinned Poky commit under version control. Update it deliberately and
validate the resulting build and boot before using a new revision.

## Write the SD card

Identify the microSD card using `lsblk -o NAME,SIZE,MODEL,TRAN,MOUNTPOINTS`.
Unmount its mounted partitions first. Select the whole-disk device, such as
`/dev/sdX`, and verify it carefully: writing the image erases that device.

```sh
sudo apt install -y bmap-tools
cd /home/pta/Documents/bb_build/yocto_build_kas/bb_personal_proj/build/tmp/deploy/images/beaglebone-yocto
ls -lh core-image-minimal-beaglebone-yocto*.wic
# Replace IMAGE.wic with the chosen file and /dev/sdX with the card device.
sudo bmaptool copy IMAGE.wic /dev/sdX
sync
```

Insert the card and power the board. If it boots the existing eMMC system, hold
the board's boot button while applying power to select the SD card. Connect a
3.3 V TTL serial adapter to the debug header and use 115200 baud, 8N1. For
example, after installing `picocom`, run `picocom -b 115200 /dev/ttyUSB0`.
Configure accounts, credentials, and services in a project layer before
deploying the image.

## Customization

Add your own BitBake layer to the Kas configuration when it is ready, and keep
recipes and `.bbappend` files there. The previous configuration referenced a
custom layer that is absent from this checkout, so this baseline starts with
Poky alone. Do not edit files in the managed Poky checkout for project changes.

See the [Kas configuration documentation](https://kas.readthedocs.io/en/latest/userguide/project-configuration.html)
and [Yocto reference BSP documentation](https://docs.yoctoproject.org/scarthgap/bsp-guide/bsp.html).
