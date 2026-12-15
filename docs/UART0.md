# UART0 debug console

[Project guides](README.md) · [USB serial console](USB_OTG.md#usb-serial-console)

J1 lets you observe SPL, U-Boot and Linux before the USB gadget comes up.
The host usually names the adapter `/dev/ttyUSB0`. Linux on the board uses
`ttyS0`. Install `picocom` on the host with `sudo apt install picocom`.

## Connect J1

With power off, connect a **3.3 V TTL** adapter to the
[J1 serial header](https://docs.beagleboard.org/boards/beaglebone/black/ch07.html).
The white dot marks pin 1. Leave the adapter's power wire disconnected.

| BeagleBone Black | USB serial adapter |
| --- | --- |
| J1 pin 1 (GND) | GND |
| J1 pin 4 (UART0 RX) | TXD |
| J1 pin 5 (UART0 TX) | RXD |

Close other serial terminals, including Minicom. Open just one terminal
at 115200 baud, 8N1, with flow control and local echo disabled.

```sh
picocom --baud 115200 --databits 8 --parity n --stopbits 1 --flow n /dev/ttyUSB0
```

Power on the board. At the `ttyS0` login prompt, type a single letter.
It should appear once. Erase it with Backspace. Exit picocom with Ctrl-A,
then Ctrl-X.

## Repeated login prompts or no keyboard input

Boot messages only confirm the board's TX path. If typing has no effect
or the board repeats its own output, check the ground and the two signal
wires. Keep J1 pin 4 driven by the adapter's TXD during normal use.
On the [Rev C schematic, sheet 4](https://www.ti.com/lit/df/tidry57/tidry57.pdf#page=8),
buffer U15 separates J1 pin 4 from the processor's RX pull-up. An open
pin 4 can therefore behave differently from a connected, idle TXD.

To isolate an RX fault, disconnect the adapter from J1 and keep its USB
plug connected to the host. Join the adapter's TXD and RXD at the ends of
the two wires and type in picocom. Each character should appear once.
If nothing appears, repeat with a short jumper directly at the adapter.
If only the direct test passes, replace the wires. If both tests fail,
try another 3.3 V TTL adapter. Remove the jumper before reconnecting J1.

A stream of `login:` prompts alone does not establish a reboot loop.
Look for repeated SPL banners, a reset reason or a restart of the kernel
timestamps. If only the prompt repeats, close extra serial clients and
repeat the RX test. The earlier investigation did not establish a UART0
pinmux fault. The USB serial console provides an independent login path.

For a cold boot capture, open the terminal before applying power. Compare
the SPL version, `Found U-Boot script /boot.scr` or `Applied bbshield.dtbo`,
the kernel model and the filesystem mounted as root. The
[boot guide](SD_CARD.md#verify-the-boot-source) explains how to interpret them.
