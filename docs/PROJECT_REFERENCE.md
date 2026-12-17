# BeagleBone Black HUD project reference

[All guides](README.md) · [Source archive](PUBLICATION.md) · [Raspberry Pi 3B handoff](RASPBERRY_PI_3B.md)

Development stopped on 17 December 2026. The project demonstrated the
display, USB services and parts of the Bluetooth link on a BeagleBone Black.
The remaining question is whether an Android phone running Waze Mod can
maintain a navigation session. The last Yocto image added Classic SPP
as the default and passed software tests. It was never flashed to the board.

![Vietnamese turn, lanes, speed limit and speed rendered from a test fixture](images/road-relay-demo.png)

*Software preview from [synthetic navigation data](../tests/navigation/turn.jsonl).
The values shown here did not come from a phone or a road test.*

## How the HUD works

1. The Android source is **Waze Mod with HUD Link**. The project depends on
   its [HLP/1 messages](https://wazemod.io.vn/en/tai-lieu/esp32/giao-thuc-hlp-v1).
   It has no integration with the standard Waze app.
2. The shield connects a CYW43012 to UART5. Linux exposes the controller
   through BlueZ. The [receiver](../meta-app/recipes-apps/bb-nav/files/main.c)
   handles a single [Classic SPP](https://wazemod.io.vn/tai-lieu/esp32/ket-noi-spp)
   stream or a [BLE GATT](https://wazemod.io.vn/en/tai-lieu/esp32/ket-noi-ble)
   subscription. The file `/etc/bb-nav/transport` selects `spp` or `ble`.
   Switching is manual. Only BLE mode advertises the GATT service.
3. The [decoder](../meta-app/recipes-apps/bb-nav/files/hlp.c) assembles UTF-8
   JSON lines up to 512 bytes including LF. Both modes share session tracking,
   keepalives and navigation state. The requested rates are 8 Hz for SPP
   and 4 Hz for BLE.
4. The [LVGL display](../meta-app/recipes-apps/bb-nav/files/display.c) presents
   the next turn, lanes, road sign and speed in Vietnamese. The normal
   [startup sequence](NAVIGATION.md#automatic-startup) waits for the framebuffer,
   radio and BlueZ. Headless mode isolates the transport during testing.

## What worked and what remains open

| Area | Evidence | Outcome |
| --- | --- | --- |
| [Boot](SD_CARD.md) | Board and SD files | Existing Debian U-Boot could skip the card. An SD `boot.scr` and `bbshield-lcd.dtb` provided a boot path through eMMC U-Boot. The kernel and root filesystem still come from microSD. |
| [USB OTG](USB_OTG.md) | Board | ECM at `192.168.7.2`, SSH, ACM login and the 16 MiB BEAGLEUSB volume worked. USB enumeration sometimes failed with error `-71`. Removing just the LCD restored USB in one comparison. The cause remains open. |
| [System services](SYSVINIT.md) | Image and board | SysVinit, BusyBox power commands, [sudo and user accounts](USER_ACCOUNTS.md) and [OpenSSH](SSH.md) were configured. The source export requires a private password before building. |
| [LCD and touch](SHIELD.md#check-backlight-and-touch) | Board | External 5 V power at P1 restored the dark ILI9486 panel. The final overlay leaves P9.23 free. The ADS7846 driver was detected. Touch calibration remains unverified. |
| [UART5 and radio](SHIELD.md#bluetooth-on-standalone-uart5) | Board | Enabling UART5 and attaching the controller with the BCM protocol at 115200 baud produced `hci0`. Some attempts timed out before firmware transfer. The Chapter 6 firmware was restored and advertising returned. |
| [BLE](NAVIGATION.md#bench-results) | Earlier board software | A Linux client exchanged HLP messages and supplied three frames. Android saw WazeHUD, but attempts repeatedly ended before ATT traffic. No sustained Android session was demonstrated. |
| [Classic SPP](NAVIGATION.md#classic-spp) | Final image and software tests | RFCOMM and dual-mode BlueZ were included. A simulated BlueZ peer exercised profile registration, settings, messages, ping and reconnect. Physical pairing and streaming remain untested. |
| [Vietnamese dashboard](NAVIGATION.md#protocol-and-tests) | Host rendering | Test fixtures exercised all four panels, Vietnamese glyphs, alerts and orientation. Rendering alone cannot verify radio delivery. |

### Two hardware constraints worth preserving

**Shared eMMC signals.** The original shield uses P8.03–05 for radio controls.
The tested eMMC reported `RST_N_FUNCTION=0x00`. Disabling its Linux device
tree node does not electrically isolate the shared pins. Read the
[shield checks](SHIELD.md#before-attaching-the-shield) and
[BeagleBone Black expansion header reference](https://docs.beagleboard.org/boards/beaglebone/black/ch08.html)
before connecting the shield. Do not drive these signals on the unmodified board.

**BLE failure boundary.** In the LightBlue capture the controller reported
a connection on handle 64, followed about 233 ms later by reason `0x3e`.
No ATT request was observed in between. The [Bluetooth controller error
reference](https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-61/out/en/architecture%2C-change-history%2C-and-conventions/controller-error-codes.html)
describes a failed connection establishment. That trace gives no evidence
of an HLP decoding error. It does not identify the radio, clock, power supply
or firmware as the cause.

## Offline verification of the exported source

On 17 December 2026 the source snapshot compiled on Linux against LVGL
9.2.2. The [test suite](../tests/navigation/check.sh) passed startup ordering,
SPP registration and reconnect, BLE framing at MTUs 23 and 247, headless
operation and all four display panels. These tests used a private D-Bus
with simulated Bluetooth services. They do not require a running board.

## Last private build

| Component | Recorded value |
| --- | --- |
| [Kas configuration](../kas/kas-beaglebone-black.yml) | Kas 5.5, Poky Scarthgap 5.0 at `0096c7084e2bcfb9f136e827a7fe94920744ac6a` |
| Machine and target | `beaglebone-yocto`, `core-image-minimal`, `meta-yocto-bsp` plus [meta-bb-custom](../meta-bb-custom/) and [meta-app](../meta-app/) |
| Boot and kernel | SD U-Boot 2024.01, existing eMMC U-Boot 2019.04, Linux 6.6.162-yocto-standard |
| Userspace | BusyBox 1.36.1, BlueZ 5.72, GLib 2.78.6, json-c 0.17, LVGL 9.2.2 and FreeType |
| Deploy directory | `build/tmp/deploy/images/beaglebone-yocto/` |
| Artifact prefix | `core-image-minimal-beaglebone-yocto.rootfs-20261217125020` |

The [SHA-256 list](reference/last-private-build.sha256) identifies the local
artifacts for this build. To check retained copies, run `sha256sum -c` with
the absolute path to the list from the deploy directory. The archive excludes
the images, account settings and radio binary. A fresh build will have
different checksums. For a software-only check, use the
[offline test procedure](NAVIGATION.md#protocol-and-tests).
