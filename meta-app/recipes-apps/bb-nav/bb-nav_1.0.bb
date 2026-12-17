SUMMARY = "Waze Mod Bluetooth Classic SPP and BLE HUD for the BeagleBone SPI shield"
LICENSE = "GPL-3.0-only & MIT"
LIC_FILES_CHKSUM = "file://wazehud/LICENSE;md5=1ebbd3e34237af26da5dc08a4e440464 \
                    file://lvgl-9.2.2/LICENCE.txt;md5=bf1198c89ae87f043108cea62460b03a"
DEPENDS = "bluez5 glib-2.0 json-c freetype"
RDEPENDS:${PN} = "bluez5 bb-shield dbus dbus-tools liberation-fonts"
SRC_URI = "git://github.com/lvgl/lvgl.git;protocol=https;branch=release/v9.2;destsuffix=nav/lvgl-9.2.2 \
           file://CMakeLists.txt;subdir=nav file://lv_conf.h;subdir=nav \
           file://hlp.h;subdir=nav file://hlp.c;subdir=nav file://main.c;subdir=nav file://display.c;subdir=nav file://display.h;subdir=nav \
           file://advert.c;subdir=nav file://advert.h;subdir=nav file://config.c;subdir=nav file://config.h;subdir=nav \
           file://wazehud;subdir=nav file://bb-nav.init file://bb-nav-wait file://main.conf file://transport"
# LVGL v9.2.2
SRCREV = "7f07a129e8d77f4984fff8e623fd5be18ff42e74"
S = "${WORKDIR}/nav"

inherit cmake pkgconfig update-rc.d
INITSCRIPT_NAME = "bb-nav"
INITSCRIPT_PARAMS = "start 99 2 3 4 5 . stop 01 0 1 6 ."
CONFFILES:${PN} += "${sysconfdir}/bluetooth/main.conf ${sysconfdir}/bb-nav/transport"

do_install:append() {
    install -Dm0644 ${S}/wazehud/NOTICE ${D}${datadir}/bb-nav/NOTICE
    install -Dm0644 ${S}/wazehud/LICENSE ${D}${datadir}/bb-nav/LICENSE
    install -Dm0755 ${WORKDIR}/bb-nav.init ${D}${sysconfdir}/init.d/bb-nav
    install -Dm0755 ${WORKDIR}/bb-nav-wait ${D}${libexecdir}/bb-nav-wait
    install -Dm0644 ${WORKDIR}/main.conf ${D}${sysconfdir}/bluetooth/main.conf
    install -Dm0644 ${WORKDIR}/transport ${D}${sysconfdir}/bb-nav/transport
}
