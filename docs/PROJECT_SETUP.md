# Build the BeagleBone Black image with Kas

[Project guides](README.md) · [Prepare a microSD card](SD_CARD.md)

The [Kas configuration](../kas/kas-beaglebone-black.yml) builds
`core-image-minimal` for `beaglebone-yocto`. The image includes
the [Bluetooth HUD](NAVIGATION.md) and [shield](SHIELD.md).

Kas pins Poky to a revision of Yocto 5.0 Scarthgap.
The `meta`, `meta-poky` and `meta-yocto-bsp` layers supply the `poky`
distribution, `linux-yocto` kernel and U-Boot without `meta-ti`.

## Workspace

Place the checkout in a directory named `bb_personal_proj`. Run Kas
from its parent so the relative layer paths resolve. The examples below
use `$HOME/yocto_build_kas`. For another location, run the following
from the checkout root once per terminal.

```sh
export BB_WORKSPACE="$(cd .. && pwd)"
```

The [public source archive](PUBLICATION.md) omits the radio firmware.
Follow the [firmware and password steps](PUBLICATION.md#before-building-from-the-snapshot)
before building.

| Path from the workspace | Purpose |
| --- | --- |
| `bb_personal_proj/kas/` | Single configuration for the board, shield and HUD |
| `bb_personal_proj/meta-bb-custom/` | Local recipes, fragments, overlays and startup scripts |
| `bb_personal_proj/meta-app/` | LVGL HUD and navigation startup settings |
| `bb_personal_proj/docs/` | Guides, reference data and `prepare-sdcard.sh` |
| `layers/poky/` | Kas-managed sources including `meta`, `meta-poky` and `meta-yocto-bsp` |
| `build/downloads/` and `build/sstate-cache/` | Cached sources and reusable task output |
| `build/tmp/` | Work files and deployed image |

## Prepare the host

Use a supported Linux host with at least 90 GB free disk space and 8 GB RAM.
On Ubuntu or Debian, install the packages listed in the
[Scarthgap system requirements](https://docs.yoctoproject.org/scarthgap/ref-manual/system-requirements.html).

```sh
sudo apt update
sudo apt install -y build-essential chrpath cpio debianutils diffstat file gawk gcc git \
  iputils-ping libacl1 liblz4-tool locales python3 python3-git python3-jinja2 \
  python3-pexpect python3-pip python3-subunit socat texinfo unzip wget xz-utils zstd pipx
locale -a | grep -i '^en_US\.utf8$'
```

If the locale is missing, run `sudo dpkg-reconfigure locales` and enable
`en_US.UTF-8`. Install Kas in an isolated environment on a new host.

```sh
pipx ensurepath
pipx install kas
```

Open a new shell if `kas` is not yet on `PATH`.

Check `kas --version`. The reference build used Kas 5.5. If you installed
Kas in a virtual environment, activate it in each new terminal.

For the two-partition SD script and manual device tree checks, install
the additional host tools.

```sh
sudo apt install dosfstools e2fsprogs fdisk parted udev bzip2 device-tree-compiler u-boot-tools openssl picocom
```

## Build an image

The image uses the `debian` development login. Review the
[account configuration](USER_ACCOUNTS.md#configure-a-password-for-new-images)
before building. The root password is locked by default.

Run one build for the board, shield and navigation HUD.

```bash
cd "${BB_WORKSPACE:-$HOME/yocto_build_kas}"
cfg=bb_personal_proj/kas/kas-beaglebone-black.yml
kas build "$cfg"
```

Kas checks out Poky and generates `build/conf/local.conf`. Keep changes
in the Kas file and local layers. The first build downloads the sources
and compiles the toolchain.

Check the boot files, image and installed packages in the same terminal.

```bash
deploy=build/tmp/deploy/images/beaglebone-yocto
ls -lh "$deploy"/{MLO,u-boot.img,zImage,am335x-boneblack.dtb}
ls -lh "$deploy"/devicetree/bbshield.dtbo "$deploy"/bbshield-boot/{boot.scr,bbshield-lcd.dtb}
ls -lh "$deploy"/core-image-minimal-beaglebone-yocto.rootfs.{tar.bz2,wic,wic.bmap,manifest}
grep -E '^bb-(nav|shield|usb-gadget) ' "$deploy"/core-image-minimal-beaglebone-yocto.rootfs.manifest
```

The manifest should list `bb-nav`, `bb-shield` and `bb-usb-gadget`.
Use this directory for [SD card preparation](SD_CARD.md). Read the
[shield hardware checks](SHIELD.md#before-attaching-the-shield) before
connecting the board.

## Rebuild after a change

Normally, rerun `kas build "$cfg"`. BitBake tracks changes to recipes,
patches and local source files. To discard only the image work directory
and regenerate the root filesystem, use the following commands.

```bash
kas shell "$cfg" -c 'bitbake -c clean core-image-minimal'
kas build "$cfg"
```

To diagnose stale kernel, bootloader or overlay files, clean their work
directories and regenerate the image. The shared
cache can still supply unchanged tasks.

```bash
kas shell "$cfg" -c 'bitbake -c clean virtual/kernel u-boot bbshield-overlay core-image-minimal'
kas build "$cfg"
```

## Troubleshooting

| Symptom | Check and resolution |
| --- | --- |
| Kas cannot find `meta-bb-custom` | Start from the workspace containing `bb_personal_proj`. Verify the local path in the Kas file. |
| `bbshield.dtbo` is absent or HDMI still binds | Verify `devicetree/bbshield.dtbo` in the deploy directory and [check the boot path](SHIELD.md#choose-the-boot-path). |
| `FDT_ERR_NOTFOUND` while applying the overlay | Use the matching base DTB with symbols and overlay from the same build. |
| `Nothing RPROVIDES 'ssh-server-openssh'` | Use the [OpenSSH image feature](SSH.md#enable-openssh-in-yocto) and rebuild. |
| A recipe fails | Start with the first failing task and its `log.do_*` path printed by BitBake. |

See the [Kas project configuration guide](https://kas.readthedocs.io/en/latest/userguide/project-configuration.html)
and [Yocto BSP guide](https://docs.yoctoproject.org/scarthgap/bsp-guide/bsp.html).
