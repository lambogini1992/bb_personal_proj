FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI:append:beaglebone-yocto = " file://usb-gadget.cfg"
SRC_URI:append:beaglebone-yocto = " file://user-leds.cfg"
