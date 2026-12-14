#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Prepare an optional SD boot path for the BBB Debian 2019.04 U-Boot.
# The hardware must have the shield removed or its eMMC lines isolated.
# This tool writes host files only. It never mounts or flashes a device.
set -euo pipefail
deploy=${1:?Usage: make-bbshield-lcd-boot.sh SHIELD_DEPLOY_DIR OUTPUT_DIR}
out=${2:?Specify a separate output directory}
for tool in fdtoverlay fdtget fdtput mkimage; do
    command -v "$tool" >/dev/null || { echo "Missing $tool" >&2; exit 1; }
done
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -r -- "$tmp"' EXIT
dt=$tmp/bbshield-lcd.dtb
overlay=${3:-$deploy/devicetree/bbshield.dtbo}
fdtoverlay -i "$deploy/am335x-boneblack.dtb" -o "$dt" "$overlay"
node() { fdtget "$dt" /__symbols__ "$1"; }

# The eMMC bootloader does not assert reset. Leave the shared pins untouched.
uart=$(node uart5)
fdtput -t s "$dt" "$uart" status disabled
fdtput -r "$dt" "$uart/bluetooth" "$(node gpio1)/emmc-reset-hog"
fdtput -d "$dt" "$uart" pinctrl-0 pinctrl-names uart-has-rtscts
for label in shield_bt_pins shield_vddio shield_vbat; do
    fdtput -r "$dt" "$(node "$label")"
    fdtput -d "$dt" /__symbols__ "$label"
done
# The first three cells of the idle group configure GPMC_A4 / GPIO1_20.
# Retain only the four known idle pads for the touch connector.
idle=$(node shield_idle)
read -r -a pins <<<"$(fdtget -tx "$dt" "$idle" pinctrl-single,pins)"
[[ ${#pins[@]} == 15 && ${pins[0]} == 50 && ${pins[3]} == 1b4 &&
   ${pins[6]} == 1a8 && ${pins[9]} == 164 && ${pins[12]} == 1a0 ]] ||
    { echo "Unexpected idle pin layout. Review the overlay." >&2; exit 1; }
fdtput -tx "$dt" "$idle" pinctrl-single,pins "${pins[@]:3}"
fdtput -t s "$dt" / model "TI AM335x BeagleBone Black with SPI LCD (SD, Bluetooth disabled)"
for label in uart5 mmc2 lcdc tda19988 mcasp0; do
    [[ $(fdtget "$dt" "$(node "$label")" status) == disabled ]]
done
for label in mmc1 spi1; do
    [[ $(fdtget "$dt" "$(node "$label")" status) == okay ]]
done
[[ $(fdtget "$dt" "$(node spi1)/display@0" compatible) == *ili9486* ]]

cat > "$tmp/boot.cmd" <<'CMD'
echo BBShield LCD-only - booting Yocto from microSD
if part uuid mmc 0:2 sdroot && load mmc 0:1 0x83000000 zImage && load mmc 0:1 0x88000000 bbshield-lcd.dtb && fdt addr 0x88000000; then
    setenv bootargs console=ttyS0,115200 root=PARTUUID=${sdroot} rootwait rw
    bootz 0x83000000 - 0x88000000
fi
echo BBShield SD boot failed
CMD
mkimage -A arm -O linux -T script -C none -n 'BBB microSD LCD-only' \
    -d "$tmp/boot.cmd" "$tmp/boot.scr"
install -m 0644 "$dt" "$tmp/boot.scr" "$out/"
