#!/bin/bash

usb_if=$1

if [ -z "$usb_if" ]; then
    printf 'Error: USB interface name is required\n' >&2
    exit 1
fi

readlink -f "/sys/class/net/$usb_if/device/driver"
usb_path=$(udevadm info -q property -p "/sys/class/net/$usb_if" | sed -n 's/^ID_PATH=//p')
printf 'USB path %s\n' "$usb_path"

profile=$(nmcli -f NAME,UUID connection show | awk '/BeagleBone/ {print $3; exit}')
printf 'Connection UUID: %s\n' "$profile"
nmcli -f match.path,match.driver,ipv4.addresses,ipv4.never-default connection show uuid "$profile"

test -n "$usb_path" && nmcli connection modify uuid "$profile" match.path "$usb_path"
nmcli connection up uuid "$profile" ifname "$usb_if"
