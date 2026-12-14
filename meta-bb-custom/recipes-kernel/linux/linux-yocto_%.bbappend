FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI:append:beaglebone-yocto = " file://usb-gadget.cfg"
SRC_URI:append:beaglebone-yocto = " file://user-leds.cfg"
SRC_URI:append:bbshield = " file://cyw43012-bt.patch file://bb-shield.cfg"
KERNEL_MODULE_AUTOLOAD:append:bbshield = " hci_uart"
# Export labels referenced by the standalone bbshield overlay.
KERNEL_DTC_FLAGS:append:bbshield = " -@"
