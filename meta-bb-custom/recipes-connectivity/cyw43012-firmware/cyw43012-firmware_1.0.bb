SUMMARY = "CYW43012C0 UART patch RAM for the BeagleBone shield"
LICENSE = "CLOSED"
SRC_URI = "file://bcm43xx.hcd"
S = "${WORKDIR}"
PACKAGE_ARCH = "${MACHINE_ARCH}"

do_install() {
    # btbcm.c tries BCM.<first root compatible>.hcd for unknown revisions.
    install -Dm 0644 ${WORKDIR}/bcm43xx.hcd \
        ${D}${nonarch_base_libdir}/firmware/brcm/BCM.ti,am335x-bone-black.hcd
}

FILES:${PN} = "${nonarch_base_libdir}/firmware/brcm/BCM.ti,am335x-bone-black.hcd"
