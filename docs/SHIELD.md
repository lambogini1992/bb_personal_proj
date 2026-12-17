# BeagleBone Black LCD, touchscreen and Bluetooth shield

[Project guides](README.md) · [SD card installation](SD_CARD.md) · [UART0](UART0.md)

This configuration targets the J1 display header and CN1 radio socket in
[the shield schematic](schematics/BB_sheild.PDF). It uses the Waveshare 3.5-inch SPI panel
and CYW43012C0 firmware from chapter 6. The MIPI connector in [Display.pdf](schematics/Display.pdf)
belongs to a different display interface.

**Confirmed LCD fix.** The BeagleBone Black ran on USB power, but the
LCD stayed dark until the external **5 V supply was connected to P1**
(the board's DC barrel jack). The LCD then worked normally with the
existing device tree. Check [shield safety](#before-attaching-the-shield)
before applying power.

The [shield overlay](../meta-bb-custom/recipes-bsp/bbshield-overlay/files/bbshield.dtso)
leaves P9.23 (GPIO1_17) unassigned on both SD boot paths. The shield
schematic shows no backlight enable signal on J1. If an extra enable wire
is fitted, the overlay no longer drives it. The panel has no GPIO
brightness control in Linux.

## Choose the boot path

**On the tested board, leave S2 released and keep the shield disconnected.**
The eMMC reported `RST_N_FUNCTION=0x00`. Its hardware reset input is disabled.
The LCD-only boot path lets you verify Yocto and the framebuffer without
assigning eMMC data lines to the radio. Both SD boot paths include the
display, touchscreen and UART5. In the “LCD-only” path, UART5 is a
standalone serial port. The shield image reserves it for Bluetooth at
startup through the `bb-shield` service.
See [Bluetooth on standalone UART5](#bluetooth-on-standalone-uart5).

| Boot path | What runs | UART evidence |
| --- | --- | --- |
| Normal power-up with the prepared card | Debian U-Boot 2019.04 in eMMC runs `boot.scr` from the SD card, then loads `zImage` and `bbshield-lcd.dtb` | `BBShield LCD-only - booting Yocto from microSD` |
| Normal power-up without the card | Original Debian system on eMMC | Debian kernel and login |
| SD boot selected by S2 at power-up | SD U-Boot 2024.01 applies `bbshield.dtbo` to the base DTB and enables Bluetooth | `Applied bbshield.dtbo` |

Use the full Bluetooth path only after the hardware checks below pass.
Both SD paths use partition 2 for the Yocto root filesystem. An eMMC
U-Boot banner alone does not identify the running operating system.
The original shield card lacked `boot.scr` and an extlinux entry, so
Debian U-Boot scanned the card and continued to Debian on eMMC.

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
   P1 supplies `5V_IN` through P9.05/06 to the [LCD module](schematics/3.5inch-RPi-LCD-A-Schematic.pdf)
   on J1 pins 2 and 4 and to the shield's radio regulator U2. USB alone
   leaves this rail unpowered. After the checks above, connect the
   [recommended 5 V, 2 A center-positive supply](https://docs.beagleboard.org/accessories/power-supplies.html)
   to P1.

## Build and install

The image includes the shield and [navigation HUD](NAVIGATION.md#build-and-install).
Use the Kas installation described in
[project setup](PROJECT_SETUP.md#prepare-the-host).

```bash
cd "${BB_WORKSPACE:-$HOME/yocto_build_kas}"
cfg=bb_personal_proj/kas/kas-beaglebone-black.yml
kas build "$cfg"
deploy=build/tmp/deploy/images/beaglebone-yocto
ls -lh "$deploy"/{MLO,u-boot.img,zImage,am335x-boneblack.dtb}
ls -lh "$deploy"/devicetree/bbshield.dtbo "$deploy"/bbshield-boot/{boot.scr,bbshield-lcd.dtb}
ls -lh "$deploy"/core-image-minimal-beaglebone-yocto.rootfs.{tar.bz2,wic}
```

Keep the files from one build together. The overlay requires a base
device tree compiled with symbols (`dtc -@`). A mismatched DTB can cause
`FDT_ERR_NOTFOUND`.

### Check the image without writing a card

From the same shell, inspect the LCD-only model and boot script.
These checks use `device-tree-compiler` and `u-boot-tools` on the host.

```bash
fdtget "$deploy/bbshield-boot/bbshield-lcd.dtb" / model
dumpimage -l "$deploy/bbshield-boot/boot.scr"
dt="$deploy/bbshield-boot/bbshield-lcd.dtb"
spi=$(fdtget "$dt" /__symbols__ spi1)
fdtget -l "$dt" "$spi"
fdtget "$dt" "$spi/touchscreen@1" compatible
uart=$(fdtget "$dt" /aliases serial5)
fdtget "$dt" "$uart" status
fdtget -l "$dt" "$uart"
fdtget -p "$dt" "$spi/display@0"
fdtget -l "$dt" /
```

Expect `TI AM335x BeagleBone Black with SPI LCD (SD, Bluetooth disabled)`
and an ARM script named `BBB microSD LCD-only`. SPI1 should have
`display@0` and `touchscreen@1`, with `ti,ads7846` on the latter.
UART5 should report `okay` and have no child nodes in this DTB.
The display property list and the root node list should both omit
`backlight`.
To check the WIC without mounting it, use the host's `sfdisk`, Python 3 and
`mdir` from the Yocto build.

```bash
image="$deploy/core-image-minimal-beaglebone-yocto.rootfs.wic"
offset=$(sfdisk --json "$image" | python3 -c '
import json, sys
table = json.load(sys.stdin)["partitiontable"]
print(table["partitions"][0]["start"] * table["sectorsize"])
')
build/tmp/sysroots-components/x86_64/mtools-native/usr/bin/mdir -i "$image@@$offset" ::/
```

Expect `MLO`, `u-boot.img`, `zImage`, `am335x-boneblack.dtb`,
`bbshield.dtbo`, `bbshield-lcd.dtb` and `boot.scr`.

### Prepare the card when ready

Both the shield WIC and [prepare-sdcard.sh](prepare-sdcard.sh) install
all seven boot files in the root of the FAT partition. The script creates
a 128 MiB boot partition and uses the remaining space for ext4. Writing
the WIC directly preserves its smaller partition sizes.

**The following script erases the selected disk.** Use a card reader,
identify the whole card and unmount its partitions. Replace `/dev/sdX`
with the actual card. Never select the USB gadget, eMMC or the disk
hosting the running root filesystem.

```bash
lsblk -o NAME,SIZE,MODEL,TRAN,MOUNTPOINTS
sudo bash bb_personal_proj/docs/prepare-sdcard.sh /dev/sdX "$deploy"
```

The script uses the two files in `bbshield-boot/` automatically.
If these files are missing, follow the
[helper instructions](SD_CARD.md#two-partitions) before running the script.

## LCD-only boot test

Power on with the card inserted, S2 released and the shield disconnected.
On J1 UART0 at 115200 8N1, look for `Found U-Boot script /boot.scr`,
then `BBShield LCD-only - booting Yocto from microSD`. On the board, run

```sh
cat /proc/device-tree/model && echo
cat /proc/cmdline
grep ' / ' /proc/mounts
cat /proc/fb
/etc/init.d/bb-shield status
```

Check that `root=PARTUUID=` selects the SD card's second partition.
On the tested board the kernel logged `EXT4-fs (mmcblk0p2)` and
`ili9486drmfb` on `fb0`. The status command returns 1 if either device
is absent. Expect this with the shield removed. A registered framebuffer
does not verify pixels on the physical panel.

If the board starts Debian instead, check the FAT partition for
`boot.scr`, `bbshield-lcd.dtb` and `zImage`. For an existing card from
the same shield build, copy the two files from `$deploy/bbshield-boot/`
alongside `zImage` and unmount the partition. Back up any existing boot
script before replacing it. To return to Debian, power down, remove the
card and power up normally.

### Verify standalone UART5

On the LCD-only path, `/dev/ttyS5` uses P8.37 (TX), P8.38 (RX), P8.31
(CTS) and P8.32 (RTS). Use the following checks after a reboot.

```sh
uart=/proc/device-tree$(tr -d '\000' </proc/device-tree/aliases/serial5)
cat "$uart/status" && echo
readlink -f /sys/class/tty/ttyS5/device
sudo grep '^5:' /proc/tty/driver/serial
sudo dmesg | grep -E '481aa000|ttyS5'
# Read the port settings only when no process owns the port.
sudo fuser /dev/ttyS5 || sudo stty -F /dev/ttyS5 speed
```

Expect `okay`, a device path containing `481aa000.serial` and a registered
UART at `0x481aa000` with an assigned IRQ. Older images can have a
`/dev/ttyS5` entry that reports `uart:unknown` and IRQ 0. Check the
loaded DTB if this happens. The `bb-shield` service checks for a Bluetooth
controller and can still report `not detected` when UART5 is working.

The tested board registered IRQ 28 and opened the port at 9600 baud
after reboot. This is the standalone port's initial speed. The Bluetooth
driver sets its own speed on the full shield path. The port belongs to
`root:dialout`, so use `sudo` with the default `debian` account. The
speed check reads the port settings without sending data.

### Bluetooth on standalone UART5

The [bb-shield service](../meta-bb-custom/recipes-support/bb-shield/files/bb-shield)
starts at `S98bb-shield` before `S99bb-nav`. On the LCD boot path it attaches
the radio with `btattach -B /dev/ttyS5 -P bcm -S 115200`. It polls for
the UART5 controller for approximately 20 seconds, then powers it on.
Each management query has a two-second timeout and the power command
has a three-second timeout. Allow roughly 10–15 seconds for
the firmware transfer. The full shield tree uses the kernel driver.

```sh
sudo /etc/init.d/bb-shield status
sudo bluetoothctl show
sudo bluetoothctl --timeout 10 scan le
```

Look for `fb0`, `hci0`, `Powered: yes` and `Discovery started`.
Use `sudo /etc/init.d/bb-shield stop` to release the port and
`sudo /etc/init.d/bb-shield start` to reattach. Repeated starts leave
an existing attachment alone. If you powered the controller off manually,
use `sudo bluetoothctl power on`. The service skips busy ports. Check
`sudo fuser /dev/ttyS5`, `/run/bb-shield-bt.log` and `sudo dmesg` on failure.

If `/run/bb-nav.log` stops at `Retrying shield startup`, run
`sudo btmgmt --timeout 2 info`. An empty index list alongside
`BCM: Reset failed (-110)` means the kernel has no usable controller
yet. A temporary `hci0` entry can appear in sysfs during startup.
Earlier scripts could wait indefinitely inside `btmgmt info` in this
state. The bounded checks let the failed attach finish and return
an error. Advertising still requires a working controller.

#### Why the original image reported `not detected`

The model string `Bluetooth disabled` describes the device tree.
`bbshield-lcd.dtb` has no `bluetooth` child under UART5. The kernel
registers the HCI UART protocols but has no instruction to attach a
controller. The original `bb-shield start` just checked for an existing
controller. Chapter 6 used a separate `hciattach` step.

On the tested board, the radio already answered an HCI version request
at 115200 baud with RTS/CTS. Generic H4 produced an `hci0` with address
`AA:AA:AA:AA:AA:AA`, then power-on timed out on opcode `0x0c56`.
Using `btattach -P bcm` loaded `brcm/BCM.ti,am335x-bone-black.hcd`.
The kernel reported `CYW43012C0 UART FCBGA sLNA`, power-on succeeded
and a 10-second BLE scan found three distinct addresses.

This method requires an already powered, awake radio. It does not
control REG_ON or the wake signals and cannot guarantee a cold start.
The [eMMC and power checks](#before-attaching-the-shield) still apply.
Never attach a second process to a busy port or use these instructions
on the full shield tree, where the kernel owns UART5.

#### Manual test on images without automatic startup

Check the port first.

```sh
uart=/proc/device-tree$(tr -d '\000' </proc/device-tree/aliases/serial5)
cat "$uart/status" && echo
ls "$uart"
sudo fuser /dev/ttyS5
sudo btmgmt info
```

Only if UART5 is `okay`, its `bluetooth` child is absent, the port has no
owner and there is no shield controller, run this in a separate terminal.
Leave it running for the entire test.

```sh
sudo btattach -B /dev/ttyS5 -P bcm -S 115200
```

Allow about 10–15 seconds for the firmware transfer. In the other
terminal, confirm that `btmgmt info` lists the shield before powering it
on. With only the shield present, run

```sh
sudo dmesg | grep -E 'BCM|CYW43012|hci0'
sudo btmgmt info
sudo bluetoothctl power on
sudo /etc/init.d/bb-shield status
sudo bluetoothctl show
sudo bluetoothctl --timeout 10 scan le
```

Expect `hci0`, `Powered: yes` and `Discovery started`. A scan needs a
nearby advertising device to return results. Ctrl+C in the manual
`btattach` terminal detaches the controller.

## Full shield boot

Only after confirming hardware reset and isolation, test with the shield
removed first. Disconnect power, hold S2 before restoring power and
check for SD SPL 2024.01 and `Applied bbshield.dtbo` on J1. A warm reboot
does not resample the boot switch. The SD boot command stops if the
overlay cannot load or apply. If the 2019 bootloader still starts, the
board has not selected the SD SPL. Keep the shield off until you verify
the reset and pin behavior during startup.

## Change just the overlay

Edit [bbshield.dtso](../meta-bb-custom/recipes-bsp/bbshield-overlay/files/bbshield.dtso).
From the same workspace, rebuild the overlay.

```sh
kas shell bb_personal_proj/kas/kas-beaglebone-black.yml -c 'bitbake -c deploy bbshield-overlay'
```

The recipe checks the overlay against the deployed base DTB and
regenerates both boot paths. Refresh the files for your active path
in the root of the FAT partition.

| Boot path | Copy from the deploy directory |
| --- | --- |
| LCD-only via eMMC U-Boot | `bbshield-boot/bbshield-lcd.dtb` and `bbshield-boot/boot.scr` |
| Full shield via SD U-Boot | `devicetree/bbshield.dtbo` |

Unmount the card before booting. Run the full Kas build to refresh
the WIC or include kernel, firmware or bootloader changes.

The [early overlay](../meta-bb-custom/recipes-bsp/u-boot/u-boot/bbshield-early.dtso)
applies to the SD U-Boot control tree at build time. The
[SD boot command](../meta-bb-custom/recipes-bsp/u-boot/u-boot/bbshield.env)
applies the Linux overlay in RAM. The LCD-only script loads a premerged
tree that keeps the four UART5 pins and removes the Bluetooth child,
P8.03–05 control pins and eMMC reset assignment. Rebuild the overlay
and helper together because older overlays combine the two pin groups.

### Troubleshoot a changed overlay

If `fdtoverlay` reports `FDT_ERR_NOTFOUND`, first confirm the base
DTB and overlay came from the same shield build. To check a newly
compiled overlay, set `overlay` to the exact file that failed. The last
successfully deployed DTBO may still be present after a failed build.

```bash
base="$deploy/am335x-boneblack.dtb"
overlay="$deploy/devicetree/bbshield.dtbo"
fdtget -p "$overlay" /__fixups__ | while read -r label; do
    fdtget "$base" /__symbols__ "$label" >/dev/null 2>&1 ||
        printf 'Missing base label %s\n' "$label"
done
```

A `unique_unit_address` warning for `channel@0` and `display@0` means
both children use SPI chip select 0. Omit the old `channel@0` and
`channel@1` placeholders. The display owns CS0 and touch owns CS1.

## Connections

| Function | BeagleBone Black pins |
| --- | --- |
| SPI1 SCK, MOSI, MISO, CS0 | P9.31, P9.29 (D0), P9.30 (D1), P9.28 |
| LCD 5 V supply, J1.2 and J1.4 | P9.05 and P9.06, supplied by the P1 DC jack |
| LCD D/C and reset | P9.27 (GPIO3_19), P9.25 (GPIO3_21) |
| Touch chip select, J1.26 | P9.42 (SPI1_CS1, ECAP0 mode 2) |
| Touch pen interrupt, J1.11 | P9.41 (GPIO0_20, active low, falling edge) |
| UART5 TX, RX, CTS, RTS | P8.37, P8.38, P8.31, P8.32 |
| BT host wake, regulator enable, device wake | P8.03 (GPIO1_6), P8.04 (GPIO1_7), P8.05 (GPIO1_2) |

Both paths disable HDMI video and audio and keep UART0 and the USB
gadget available. Only the full shield path drives GPIO1_20 low for
eMMC reset. The LCD and touch controller share SPI1 at 1 MHz. Expect slow
full-screen updates. The [AM335x pin table](https://www.ti.com/lit/ds/symlink/am3358.pdf)
lists SPI1_CS1 on ECAP0 in mode 2. The second pads on P9.41 and P9.42
stay inputs. The overlay replaces the base tree's CLKOUT2 on P9.41.

## Check backlight and touch

After the [hardware checks](#before-attaching-the-shield), confirm that
P1 supplies 5 V and check the framebuffer from SSH or UART.

```sh
cat /proc/fb
ls /sys/class/backlight/
```

Expect `ili9486drmfb` and no `backlight` entry for the shield. The old
`/sys/class/backlight/backlight/brightness` commands no longer apply.
If that entry remains, check which DTB or overlay the bootloader loaded.

### The framebuffer is present but the panel stays dark

During bring-up the panel stayed dark even with P9.23 high. Connecting
the missing external 5 V supply at P1 restored normal LCD operation.

To diagnose a recurrence, read the TPS65217 status register on the board.

```sh
sudo dd if=/sys/kernel/debug/regmap/0-0024/registers bs=7 skip=10 count=1
```

This command reads the line for register `0a` in this kernel's text
format. On the tested board it returned `0a: 84`. In the
[TPS65217 STATUS register](https://www.ti.com/lit/ds/symlink/tps65217.pdf),
bit 2 was set (USB present) and bit 3 was clear (DC input absent).
The [BeagleBone power table](https://docs.beagleboard.org/boards/beaglebone/black/ch08.html)
shows that USB alone leaves P9.05/06 unpowered. The shield routes those
pins to both J1.2/J1.4 and the radio supply.

**Do not add barrel power to the complete shield with the shared eMMC
lines connected on the tested board.** Review the
[hardware checks](#before-attaching-the-shield) first. With all power
removed, verify isolation and the LCD connections. Once the LCD can
be powered safely, start from a cold boot so the controller is powered
when Linux initializes the panel.

### Check touch input

For touch, find the `ADS7846 Touchscreen` block and its `Handlers` line.
Replace `eventN` with that entry. Tap and drag on the panel, then press
Ctrl+C. Expect binary input records and an increasing interrupt count.

```sh
sudo dmesg | grep -Ei 'ads7846|ili9486|pinctrl'
cat /proc/bus/input/devices
grep -i ads7846 /proc/interrupts
sudo hexdump -C /dev/input/eventN
grep -i ads7846 /proc/interrupts
```

If the count stays flat, check J1.11 and the P9.41 pull-up. If interrupts
arrive without input records, check CS1 on J1.26 and MISO on J1.21.
The driver reads a logical pen-down value, so the GPIO must be active
low. The 60-ohm X plate and pressure limit of 255 come from chapter 6
and still need testing on the fitted panel. Touch produces Linux input
events. The text console has no graphical touch controls.

## Verify the display and radio

These checks apply to the full shield path after the hardware checks
pass and the shield is fitted with all power disconnected.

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
