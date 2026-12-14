do_install:append:beaglebone-yocto() {
    install -d ${D}${sysconfdir}/sudoers.d
    echo '%sudo ALL=(ALL:ALL) ALL' > ${D}${sysconfdir}/sudoers.d/10-bb-admin
    chmod 0440 ${D}${sysconfdir}/sudoers.d/10-bb-admin
}
