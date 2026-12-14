# BusyBox ifup treats /en* as a literal device. The board uses eth0.
do_install:append:beaglebone-yocto() {
    sed -i '/^auto \/en\*=eth$/d' ${D}${sysconfdir}/network/interfaces
}
