# Build BeagleBone Black images with Kas

[Project guides](README.md) · [Prepare a microSD card](SD_CARD.md)

This project builds `core-image-minimal` for BeagleBone Black using the Yocto
Project reference BSP in Poky. The Kas configuration selects Yocto 5.0
Scarthgap, `MACHINE = "beaglebone-yocto"`, and the `poky` distribution. It
pins Poky to a commit and uses its `meta`, `meta-poky`, and `meta-yocto-bsp`
layers. The reference BSP selects `linux-yocto` and U-Boot.

The project started with a TI BSP proposal. The current configuration
uses the upstream Poky reference BSP without `meta-ti`. Both profiles
use `MACHINE = "beaglebone-yocto"` and build `core-image-minimal`.
The pinned revision is in the [base Kas file](../kas/kas-beaglebone-black.yml).

## Workspace

Run the host commands from `/home/pta/Documents/bb_build/yocto_build_kas`.
On another host, place the project checkout in a directory named
`bb_personal_proj` and start Kas from its parent. The relative layer
and repository paths in the YAML files depend on this layout.

| Path from the workspace | Purpose |
| --- | --- |
| `bb_personal_proj/kas/` | Base and shield build configurations |
| `bb_personal_proj/meta-bb-custom/` | Local recipes, fragments, overlays and startup scripts |
| `bb_personal_proj/docs/` | Guides, schematics and `prepare-sdcard.sh` |
| `layers/poky/` | Kas-managed sources including `meta`, `meta-poky` and `meta-yocto-bsp` |
| `build/downloads/` and `build/sstate-cache/` | Cached sources and reusable task output |
| `build/tmp/` and `build/tmp-shield/` | Separate work and deploy trees |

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

On the original workstation, activate the existing environment in
each new terminal. Kas 5.5 was used to verify these builds.

```bash
source /home/pta/venvs/kas/bin/activate
kas --version
```

For the two-partition SD script and manual device tree checks, install
the additional host tools.

```sh
sudo apt install dosfstools e2fsprogs fdisk parted udev bzip2 device-tree-compiler u-boot-tools openssl picocom
```

## Build an image

Both profiles use the `debian` development login. Review the
[default password and how to change it](USER_ACCOUNTS.md#configure-a-password-for-new-images)
before building. The root password is locked by default.

Choose one profile. The first block selects the standard board.

```bash
cd /home/pta/Documents/bb_build/yocto_build_kas
cfg=bb_personal_proj/kas/kas-beaglebone-black.yml
deploy=build/tmp/deploy/images/beaglebone-yocto
```

For the [shield profile](../kas/kas-beaglebone-black-shield.yml), use this block instead.
It adds the `bbshield` machine override, the overlay recipe, BlueZ and
the LCD-only boot files. Read the [hardware checks](SHIELD.md#before-attaching-the-shield)
before connecting the board.

```bash
cd /home/pta/Documents/bb_build/yocto_build_kas
cfg=bb_personal_proj/kas/kas-beaglebone-black-shield.yml
deploy=build/tmp-shield/deploy/images/beaglebone-yocto
```

Build and inspect the selected profile from that same shell.

```bash
kas build "$cfg"
ls -lh "$deploy"/{MLO,u-boot.img,zImage,am335x-boneblack.dtb}
ls -lh "$deploy"/core-image-minimal-beaglebone-yocto.rootfs.{tar.bz2,wic,wic.bmap,manifest}
kas shell "$cfg" -c 'bitbake-layers show-layers'
```

Kas checks out the pinned Poky revision and writes the build configuration.
The first build downloads the sources and compiles the toolchain. Keep
project changes in [meta-bb-custom](../meta-bb-custom/) and the Kas files.
Kas can regenerate `build/conf/local.conf` when switching profiles.
Keep the same `cfg` and `deploy` pair throughout a build and installation.

## Rebuild after a change

Normally, rerun `kas build "$cfg"`. BitBake tracks changes to recipes,
patches and local source files. To discard only the image work directory
and regenerate the root filesystem, use the following commands.

```bash
kas shell "$cfg" -c 'bitbake -c clean core-image-minimal'
kas build "$cfg"
```

For a clean shield kernel, U-Boot and overlay build, select the shield
profile first. Run this when diagnosing stale artifacts. The shared
cache can still supply unchanged tasks.

```bash
kas shell "$cfg" -c 'bitbake -c clean virtual/kernel u-boot bbshield-overlay core-image-minimal'
kas build "$cfg"
```

To inspect an alternate Poky target, use
`kas build "$cfg" -t core-image-base`. The local image append and SD
script target `core-image-minimal`. The alternate target does not
automatically inherit those image customizations.

## Troubleshooting

| Symptom | Check and resolution |
| --- | --- |
| Kas cannot find `meta-bb-custom` | Start from the workspace containing `bb_personal_proj`. Verify the local path in the base YAML. |
| `bbshield.dtbo` is absent or HDMI still binds | Check the profile and deploy directory. The standard output does not include the overlay. Use `build/tmp-shield` and [check the boot path](SHIELD.md#choose-the-boot-path). |
| `FDT_ERR_NOTFOUND` while applying the overlay | The standard base DTB lacks the required symbols. Use the matching DTB and overlay from one shield build. |
| `Nothing RPROVIDES 'ssh-server-openssh'` | Use the [OpenSSH image feature](SSH.md#enable-openssh-in-yocto) and rebuild. |
| A recipe fails | Start with the first failing task and its `log.do_*` path printed by BitBake. Use the same Kas profile to reproduce it. |

See the [Kas project configuration guide](https://kas.readthedocs.io/en/latest/userguide/project-configuration.html)
and [Yocto BSP guide](https://docs.yoctoproject.org/scarthgap/bsp-guide/bsp.html).
