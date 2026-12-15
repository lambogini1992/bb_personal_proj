IMAGE_INSTALL:append:beaglebone-yocto = " bb-usb-gadget sudo util-linux-lsblk"
IMAGE_INSTALL:append:bbshield = " bb-shield"
IMAGE_FEATURES:append:beaglebone-yocto = " ssh-server-openssh"

inherit extrausers

# Development login for both BBB images. Set to "" to use the private hash.
BB_DEBIAN_PASSWORD ?= "tmppwd"
include conf/bb-debian-password.inc
BB_DEBIAN_PASSWORD_HASH ?= "!"
BB_ROOT_PASSWORD_HASH ?= "!"

do_rootfs[depends] += "openssl-native:do_populate_sysroot"
python do_rootfs:prepend:beaglebone-yocto () {
    import subprocess

    password = d.getVar("BB_DEBIAN_PASSWORD")
    if password:
        # extrausers passes the crypt hash through a double-quoted shell string.
        hashed = subprocess.check_output(
            ["openssl", "passwd", "-6", "-stdin"], input=password, text=True
        ).strip()
        d.setVar("BB_DEBIAN_PASSWORD_HASH", hashed.replace("$", "\\$"))
}

EXTRA_USERS_PARAMS:append:beaglebone-yocto = " \
    usermod -p '${BB_ROOT_PASSWORD_HASH}' root; \
    useradd -m -U -G sudo -s /bin/sh -p '${BB_DEBIAN_PASSWORD_HASH}' debian; \
"
