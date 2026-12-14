FILESEXTRAPATHS:prepend := "${THISDIR}/${PN}:"
SRC_URI:append:bbshield = " file://bb-shield-sd.patch \
    file://bbshield-early.dtso;subdir=git/arch/arm/dts \
    file://bbshield.env;subdir=git/board/ti/am335x \
"
