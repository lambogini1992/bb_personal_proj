SUMMARY = "UART5 Bluetooth startup and LCD checks for the BeagleBone shield"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://${COMMON_LICENSE_DIR}/MIT;md5=0835ade698e0bcf8506ecda2f7b4f302"
SRC_URI = "file://bb-shield"
S = "${WORKDIR}"
PACKAGE_ARCH = "${MACHINE_ARCH}"
RDEPENDS:${PN} = "bluez5 bluez5-noinst-tools cyw43012-firmware kernel-module-hci-uart"

inherit update-rc.d
INITSCRIPT_NAME = "bb-shield"
INITSCRIPT_PARAMS = "start 99 2 3 4 5 ."

do_install() {
    install -Dm 0755 ${WORKDIR}/bb-shield ${D}${sysconfdir}/init.d/bb-shield
}
