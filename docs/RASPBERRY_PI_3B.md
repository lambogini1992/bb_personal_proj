# Raspberry Pi 3 Model B handoff

[Project reference](PROJECT_REFERENCE.md) · [HUD protocol and tests](NAVIGATION.md#protocol-and-tests)

The Raspberry Pi 3 Model B is the planned successor. This repository
contains the BeagleBone implementation only. No Pi image, wiring or radio
session has been validated.

## First milestone

Run the existing decoder and BlueZ receiver **headless** on a Pi. Test a
real Waze Mod session before adding display hardware. This isolates the
main unresolved question from the BeagleBone's USB and shield problems.

The [Pi 3 Model B specifications](https://www.raspberrypi.com/products/raspberry-pi-3-model-b/)
list onboard Bluetooth, BLE, Ethernet and a 40-pin GPIO header. Start
with Raspberry Pi OS and wired Ethernet for SSH and logs. Use the OS
controller setup. Leave the CYW43012 shield, its patch file, UART5 and
`btattach` on the BeagleBone. There is no dependency on `192.168.7.2`.

1. Check `bluetoothctl list`, `bluetoothctl show` and `sudo btmgmt info`.
   Record the controller index, current settings and supported modes.
   Check for BR/EDR, LE and kernel RFCOMM support. The current receiver
   assumes `hci0` and management index 0.
2. Follow the [host build](NAVIGATION.md#protocol-and-tests) on the Pi.
   Set `lvgl` to a local LVGL 9.2.2 source tree in place of the Yocto
   work directory. The [recipe](../meta-app/recipes-apps/bb-nav/bb-nav_1.0.bb)
   pins revision `7f07a129e8d77f4984fff8e623fd5be18ff42e74`.
   Run the offline tests with the Pi-native executable.
3. With only one receiver running, try `sudo "$build/bb-nav" --spp --headless`.
   Check for Serial Port profile registration. Use the
   [interactive pairing procedure](NAVIGATION.md#pair-wazehud-for-classic-spp)
   in a second terminal. Select the Pi's actual adapter name and Classic
   SPP in Waze Mod. The BeagleBone service scripts and alias may be absent.
4. While stationary, record the Android and Waze Mod versions, connection
   time, first HLP message, keepalives and disconnect reason. Keep raw
   traces private. Stop SPP before trying `sudo "$build/bb-nav" --ble --headless`.
   Use the in-app BLE picker for this separate test.

For the acceptance test, receive real navigation updates for 15 minutes,
disconnect and reconnect twice, and repeat after a cold boot. Confirm that
a lost link clears stale directions. Record SPP and BLE outcomes separately.

## Porting map

| Existing code | Decision for the Pi |
| --- | --- |
| [HLP decoder](../meta-app/recipes-apps/bb-nav/files/hlp.c), [settings](../meta-app/recipes-apps/bb-nav/files/config.c), [test fixtures](../tests/navigation/) | Keep the session logic, sample data and tests. Check the settings directory and permissions. |
| [BlueZ receiver](../meta-app/recipes-apps/bb-nav/files/main.c) and [advertiser](../meta-app/recipes-apps/bb-nav/files/advert.c) | Keep the protocol. Discover the adapter if its index differs. Review system BlueZ configuration before changing it. |
| [LVGL dashboard](../meta-app/recipes-apps/bb-nav/files/display.c) | Preserve the Vietnamese panels and icons. Check the framebuffer device, stride, orientation, XRGB8888 format, virtual console and Liberation Sans font. Adapt the display backend if the Pi exposes DRM/KMS or RGB565. |
| [Boot gate](../meta-app/recipes-apps/bb-nav/files/bb-nav-wait) and [SysV service](../meta-app/recipes-apps/bb-nav/files/bb-nav.init) | Replace the AM335x serial path, `/dev/ttyS5` and fixed `fb0` checks. Use the target init system to wait for D-Bus, a powered controller, BlueZ and the selected display. Verify restart after a delayed radio or display. |
| [Application layer](../meta-app/conf/layer.conf) and [recipe](../meta-app/recipes-apps/bb-nav/bb-nav_1.0.bb) | Remove the `bb-custom` layer and `bb-shield` runtime dependencies in the successor. Review the D-Bus and shield appends. Avoid overwriting the Pi's system Bluetooth configuration. |
| [BeagleBone BSP](../meta-bb-custom/) | Retire its MLO, U-Boot patch, SD scripts, AM335x overlays, eMMC handling, USB gadget and firmware recipe for this port. |

## Display and Yocto follow-up

Power down before fitting a display. Compare the exact panel revision and
[LCD pinout](https://www.lcdwiki.com/3.5inch_RPi_Display) with the
[Pi GPIO documentation](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html)
and [SPI configuration](https://www.raspberrypi.com/documentation/computers/configuration.html).
Check power, signal levels, chip selects, reset, rotation and touch IRQ.
Do not transplant the BeagleBone shield wiring. Verify the four panels with
the same synthetic fixtures before enabling automatic startup.

If returning to Yocto, start a new Kas configuration with Poky and a pinned
Scarthgap revision of `meta-raspberrypi`. Choose one target, either
[raspberrypi3](https://github.com/agherzan/meta-raspberrypi/blob/scarthgap/conf/machine/raspberrypi3.conf)
for 32-bit ARM or [raspberrypi3-64](https://github.com/agherzan/meta-raspberrypi/blob/scarthgap/conf/machine/raspberrypi3-64.conf)
for AArch64. Verify an unmodified Pi image first, then add the portable HUD
recipe. Keep the [WazeHUD attribution](PUBLICATION.md#source-and-licenses)
with the port.
