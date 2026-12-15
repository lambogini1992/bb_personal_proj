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

# Keep the first pin group and drop only the expected second group.
keep_pins() {
    local owner keep drop
    owner=$(node "$1")
    keep=$(fdtget -tx "$dt" "$(node "$2")" phandle)
    drop=$(fdtget -tx "$dt" "$(node "$3")" phandle)
    [[ $(fdtget -tx "$dt" "$owner" pinctrl-0) == "$keep $drop" ]] ||
        { echo "Unexpected $1 pin groups. Rebuild the shield overlay." >&2; exit 1; }
    fdtput -tx "$dt" "$owner" pinctrl-0 "$keep"
}

# Leave UART5 available as ttyS5 with RTS/CTS. The eMMC bootloader does
# not assert reset, so remove the radio and its shared GPIOs together.
uart=$(node uart5)
keep_pins uart5 shield_uart5_pins shield_bt_pins
keep_pins am33xx_pinmux shield_idle shield_emmc_reset_pins
fdtput -r "$dt" "$uart/bluetooth" "$(node gpio1)/emmc-reset-hog"
for label in shield_emmc_reset_pins shield_bt_pins shield_vddio shield_vbat; do
    fdtput -r "$dt" "$(node "$label")"
    fdtput -d "$dt" /__symbols__ "$label"
done
fdtput -t s "$dt" / model "TI AM335x BeagleBone Black with SPI LCD (SD, Bluetooth disabled)"
for label in mmc2 lcdc tda19988 mcasp0; do
    [[ $(fdtget "$dt" "$(node "$label")" status) == disabled ]]
done
for label in mmc1 spi1 uart5; do
    [[ $(fdtget "$dt" "$(node "$label")" status) == okay ]]
done
[[ $(fdtget "$dt" /aliases serial5) == "$uart" ]]
fdtget "$dt" "$uart" uart-has-rtscts >/dev/null
[[ $(fdtget "$dt" "$(node spi1)/display@0" compatible) == *ili9486* ]]
[[ $(fdtget "$dt" "$(node spi1)/touchscreen@1" compatible) == ti,ads7846 ]]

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
