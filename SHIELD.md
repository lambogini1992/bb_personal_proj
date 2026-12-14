# BeagleBone Black LCD and Bluetooth shield

This configuration targets the J1 display header and CN1 radio socket in
`bb_sch_project/BB_sheild.PDF`. It uses the Waveshare 3.5-inch SPI panel
and CYW43012C0 firmware from chapter 6. The MIPI connector in `Display.pdf`
belongs to a different display interface.

## Before attaching the shield

**Keep the shield off until you have checked eMMC reset and power sequencing.**
P8.03, P8.04 and P8.05 also connect to the onboard eMMC. The
[BeagleBoard expansion guide](https://docs.beagleboard.org/boards/beaglebone/black/ch08.html)
requires the eMMC to be held in reset before these signals are driven.
If hardware reset is disabled, keep the shield off and use the
[LCD-only boot test](#lcd-only-boot-test) to check the SD image.

1. With the shield removed, boot the existing Debian system. Identify the
   eMMC by its `MMC` type. The SD card reports `SD`. Use the eMMC device
   name from the first command in the second command below. The example
   assumes `mmcblk1` and requires `mmc-utils`.

   ```sh
   grep -H . /sys/block/mmcblk*/device/type
   sudo mmc extcsd read /dev/mmcblk1 | grep RST_N_FUNCTION
   ```

   Check for `0x01` (hardware reset enabled). If this is missing or different,
   stop and check the board revision and eMMC configuration. The
   [reset setting](https://kernel.googlesource.com/pub/scm/utils/mmc/mmc-utils.git/+/075b73452b3eb1a55b553351380627269839e482/mmc_cmds.c)
   is permanent. This project only reads it during this manual check.
2. Check the actual hardware for early drive on the shared pins. The
   schematic connects `BT_HOST_WAKE_3V3` directly to P8.03 with a pull-up
   to the shield rail. U1's enable is tied to the 1.8 V rail through R5.
   Verify the shield cannot drive the shared lines before eMMC reset or
   drive the processor before its I/O rail is ready. If that cannot be
   guaranteed, isolate or reroute these lines before testing. Holding S2
   selects the boot source and does not isolate the eMMC.
3. With the board and shield unpowered, verify orientation and supplies.
   J1 and regulator U2 use `5V_IN` from P9.05/06. USB alone leaves this
   rail unpowered. Use the [recommended 5 V, 2 A center-positive barrel
   supply](https://docs.beagleboard.org/accessories/power-supplies.html)
   with adequate current for the attached hardware.

## Build and install

From the workspace containing the project, run the shield configuration.

```sh
cd /home/pta/Documents/bb_build/yocto_build_kas
kas build bb_personal_proj/kas/kas-beaglebone-black-shield.yml
deploy=build/tmp-shield/deploy/images/beaglebone-yocto
ls -lh "$deploy"/{MLO,u-boot.img,zImage,am335x-boneblack.dtb,devicetree/bbshield.dtbo,core-image-minimal-beaglebone-yocto.rootfs.tar.bz2}
```

Use **all six files from the shield directory**. The shield profile
builds the upstream `am335x-boneblack.dts` with symbols (`dtc -@`) so
U-Boot can resolve the labels in `bbshield.dtbo`. The normal Kas profile
still uses `build/tmp`. Mixing those artifacts can break overlay loading.

The account settings come from the same image recipe.
Plain text in a password hash field can prevent login. Check access
with the shield removed first.

Use a spare microSD card. The following command **erases the selected
disk**. Confirm the device, unmount its partitions, and replace
`/dev/sdX` with the whole card. Avoid the small BEAGLEUSB gadget disk.

```sh
lsblk -o NAME,SIZE,MODEL,TRAN,MOUNTPOINTS
sudo bash bb_personal_proj/prepare-sdcard.sh /dev/sdX "$deploy"
```

The script copies `devicetree/bbshield.dtbo` to `/bbshield.dtbo` on the
FAT partition alongside `MLO`, `u-boot.img`, `zImage` and
`am335x-boneblack.dtb`. The shield WIC uses the same boot files.
Both use the shield U-Boot command, which reads the root PARTUUID from
microSD partition 2 and applies the overlay in RAM. A missing overlay or
a failed apply stops the boot at U-Boot. The regular image keeps extlinux.

First test the boot with the shield disconnected. Hold **S2** while
applying power to boot the card's SPL and U-Boot. Check J1 UART0 for
the message `Applied bbshield.dtbo` and the kernel's shield model. On this first boot,
expect Bluetooth timeouts with the radio absent. The drivers may still
register a framebuffer and an HCI device. Use this boot to verify the
boot source, console access and the reset signal on GPIO1_20. If you see
the old eMMC bootloader, resolve the boot source before mounting the shield.
Once the hardware checks pass, power down completely, fit the shield
and use S2 again on power-up.

## LCD-only boot test

This optional path is for the Debian eMMC U-Boot 2019.04 that scans
microSD partition 1 for `/boot.scr`. It starts the shield image's kernel
and root filesystem from the card. Its separate DTB enables the LCD
driver, disables UART5 and eMMC, and leaves the shared signals alone.
**Keep the shield disconnected** until its shared lines are isolated.
This test does not establish that the physical LCD or Bluetooth works.

After building the shield image, generate the two additional files
on the host. The helper uses `device-tree-compiler` and `u-boot-tools`.

```sh
cd /home/pta/Documents/bb_build/yocto_build_kas
deploy=build/tmp-shield/deploy/images/beaglebone-yocto
bash bb_personal_proj/make-bbshield-lcd-boot.sh "$deploy" "$deploy/lcd-only"
```

Copy `lcd-only/bbshield-lcd.dtb` and `lcd-only/boot.scr` to the root of
the card's FAT partition alongside `zImage`. Check for an existing boot
script before copying. These optional files must be added again after
recreating the card. Start normally **without pressing S2**. Using S2
can bypass the script and select the full Bluetooth configuration.

The UART should show `Found U-Boot script /boot.scr` followed by
`BBShield LCD-only - booting Yocto from microSD`. Verify the kernel's
`root=PARTUUID` matches microSD partition 2 and look for
`ili9486drmfb` on `fb0`. The startup check will report Bluetooth absent.
To undo the test, power down and remove the card, or remove just
`boot.scr` and `bbshield-lcd.dtb` from the card's FAT partition.

## Change just the overlay

Edit [bbshield.dtso](meta-bb-custom/recipes-bsp/bbshield-overlay/files/bbshield.dtso).
From the same workspace, rebuild it with the shield configuration.

```sh
kas shell bb_personal_proj/kas/kas-beaglebone-black-shield.yml -c 'bitbake -c deploy bbshield-overlay'
```

The recipe tests the overlay against the deployed base DTB using
`fdtoverlay`. For an SD card already prepared with **this overlay version
of U-Boot**, replace only `bbshield.dtbo` on the FAT partition with the
file from `$deploy/devicetree/`. Unmount it before booting. Rebuild the
full image to update the WIC or change kernel, firmware or bootloader files.

The [early overlay](meta-bb-custom/recipes-bsp/u-boot/u-boot/bbshield-early.dtso)
is applied at build time to U-Boot's own control tree. SPL still asserts
eMMC reset before Linux starts. The separate [boot command](meta-bb-custom/recipes-bsp/u-boot/u-boot/bbshield.env)
loads the Linux overlay from the card. Neither overlay edits the upstream
DTS files. The remaining kernel patch adds the CYW43012 driver match.

## Connections

| Function | BeagleBone Black pins |
| --- | --- |
| SPI1 SCK, MOSI, MISO, CS0 | P9.31, P9.29 (D0), P9.30 (D1), P9.28 |
| LCD D/C and reset | P9.27 (GPIO3_19), P9.25 (GPIO3_21) |
| UART5 TX, RX, CTS, RTS | P8.37, P8.38, P8.31, P8.32 |
| BT host wake, regulator enable, device wake | P8.03 (GPIO1_6), P8.04 (GPIO1_7), P8.05 (GPIO1_2) |

The shield build omits HDMI video and audio, holds eMMC reset low on
GPIO1_20, and leaves UART0 and the USB gadget available. The LCD starts
at 1 MHz with the chapter 6 wiring. Expect slow full-screen updates.
The schematic shows no P9.23 backlight control. Touch IRQ and CS stay
idle. Touch input, Wi-Fi and a graphical desktop are outside this build.

## Verify the display and radio

Look for red, green and blue blocks, two probe results and the login
prompt on the LCD. The kernel's ILI9486 DRM driver supplies a 480 × 320
framebuffer for `tty1`. The startup check also prints the results on
the boot console. From SSH or a serial login, run these on the board.

```sh
cat /proc/device-tree/model && echo
cat /proc/fb
/etc/init.d/bb-shield status
sudo /etc/init.d/bb-shield start
sudo dmesg | grep -Ei 'ili9486|spi1|Bluetooth|hci0|BCM|firmware|pinctrl'
sudo btmgmt info
sudo bluetoothctl show
sudo bluetoothctl power on
sudo bluetoothctl --timeout 10 scan on
```

The status command checks for an ILI9486 framebuffer and an HCI controller
on UART5. A registered framebuffer cannot confirm that the panel received
SPI data. Check the colors visually. For Bluetooth, check that BlueZ
reports a powered controller and can find a known nearby advertising device.

Linux owns UART5 through serdev with RTS/CTS at 115200 baud. The driver
drives device wake active high, configures host wake active low and
requests the chapter 6 firmware from
`/lib/firmware/brcm/BCM.ti,am335x-bone-black.hcd`. Do not run
`hciattach` on this port. If the radio is missing, check for errors in
the log, confirm the controller supply and inspect UART activity at TP28
through TP31. Use TP32, TP33 and TP34 for host wake, device wake and
regulator enable respectively. The UART test points use 1.8 V logic.

To return to the regular build, remove power and the shield and boot the
normal card. No eMMC contents or permanent settings are changed by the build.
