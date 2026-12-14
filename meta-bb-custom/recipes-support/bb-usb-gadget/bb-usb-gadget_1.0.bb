SUMMARY = "BeagleBone USB Ethernet and mass-storage gadget"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"

SRC_URI = "file://bb-usb-gadget"
S = "${WORKDIR}"
DEPENDS = "dosfstools-native"
# g_multi requests ECM and ACM by usbfunc alias at bind time. They do not
# appear in its modules.dep entry, so package them explicitly.
RDEPENDS:${PN} = "kernel-module-g-multi kernel-module-usb-f-ecm kernel-module-usb-f-acm"
inherit update-rc.d
INITSCRIPT_NAME = "bb-usb-gadget"
INITSCRIPT_PARAMS = "defaults 99 01"

do_install() {
    install -d ${D}${sysconfdir}/init.d ${D}${localstatedir}/lib/bb-usb-gadget
    install -m 0755 ${WORKDIR}/bb-usb-gadget ${D}${sysconfdir}/init.d/bb-usb-gadget
    dd if=/dev/zero of=${D}${localstatedir}/lib/bb-usb-gadget/disk.img bs=1M count=16
    mkfs.vfat -n BEAGLEUSB ${D}${localstatedir}/lib/bb-usb-gadget/disk.img
}

FILES:${PN} += "${localstatedir}/lib/bb-usb-gadget/disk.img"
