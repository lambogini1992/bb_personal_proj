# BeagleBone Black user LEDs

[Project guides](README.md) · [Kernel configuration](../meta-bb-custom/recipes-kernel/linux/linux-yocto/user-leds.cfg)

The goal was to reproduce the familiar activity indicators from the
factory image. The upstream `am335x-bone-common.dtsi` already contains
the GPIO assignments. The [kernel append](../meta-bb-custom/recipes-kernel/linux/linux-yocto_%25.bbappend)
adds `user-leds.cfg` to enable the LED class, GPIO driver and triggers.

| LED | Device name | Default trigger | What to expect |
| --- | --- | --- | --- |
| USR0 | `beaglebone:green:heartbeat` | `heartbeat` | A periodic pulse |
| USR1 | `beaglebone:green:mmc0` | `mmc0` | Activity on the first MMC controller |
| USR2 | `beaglebone:green:usr2` | `cpu0` | CPU activity |
| USR3 | `beaglebone:green:usr3` | `mmc1` | Activity on the second MMC controller |

## Check on the board

The active trigger appears in square brackets.

```sh
ls /sys/class/leds
for led in /sys/class/leds/beaglebone:green:*; do
    echo "$led: $(cat "$led/trigger")"
done
```

An idle storage LED can be normal. The shield trees disable the eMMC
controller, so its activity trigger may be absent. If all four LED
directories are missing, check the running model and kernel with
`cat /proc/device-tree/model` and `uname -r`. Verify you installed the
kernel and DTB from the same [build](PROJECT_SETUP.md#build-an-image).
