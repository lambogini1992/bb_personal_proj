FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI:append:beaglebone-yocto = " file://sysv-power.cfg file://tee.cfg"
