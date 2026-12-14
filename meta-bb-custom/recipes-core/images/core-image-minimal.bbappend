IMAGE_INSTALL:append:beaglebone-yocto = " bb-usb-gadget sudo"
IMAGE_INSTALL:append:bbshield = " bb-shield"
IMAGE_FEATURES:append:beaglebone-yocto = " ssh-server-openssh"

inherit extrausers

# Keep accounts locked unless a local password hash is supplied.
include conf/bb-debian-password.inc
BB_DEBIAN_PASSWORD_HASH ?= "!"
BB_ROOT_PASSWORD_HASH ?= "!"
EXTRA_USERS_PARAMS:append:beaglebone-yocto = " \
    usermod -p '${BB_ROOT_PASSWORD_HASH}' root; \
    useradd -m -U -G sudo -s /bin/sh -p '${BB_DEBIAN_PASSWORD_HASH}' debian; \
"
