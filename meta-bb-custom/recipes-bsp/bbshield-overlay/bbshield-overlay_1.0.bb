SUMMARY = "SPI display, resistive touch and CYW43012 overlay for the BeagleBone Black"
LICENSE = "GPL-2.0-only"
SRC_URI = "file://bbshield.dtso file://make-bbshield-lcd-boot.sh"

inherit devicetree

DEPENDS += "u-boot-mkimage-native"

COMPATIBLE_MACHINE = "^$"
COMPATIBLE_MACHINE:bbshield = "beaglebone-yocto"
DT_FILES = "bbshield.dtso"

# The Debian eMMC bootloader looks for boot.scr on the SD FAT partition.
# The helper also checks the overlay against the kernel's actual base tree.
do_deploy[depends] += "virtual/kernel:do_deploy"
do_deploy:append() {
    bash ${WORKDIR}/make-bbshield-lcd-boot.sh ${DEPLOY_DIR_IMAGE} \
        ${DEPLOYDIR}/bbshield-boot ${DEPLOYDIR}/devicetree/bbshield.dtbo
}
