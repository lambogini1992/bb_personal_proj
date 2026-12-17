# Dẫn đường Waze – Waze Mod Bluetooth HUD

[Project guides](README.md) · [Shield setup](SHIELD.md) · [microSD installation](SD_CARD.md)

The BeagleBone Black runs an LVGL dashboard on the 480 × 320 ILI9486 panel.
Waze Mod on Android sends navigation data directly to the CYW43012 over
[Bluetooth Classic SPP](https://wazemod.io.vn/tai-lieu/esp32/ket-noi-spp)
by default. [BLE GATT](https://wazemod.io.vn/en/tai-lieu/esp32/ket-noi-ble)
is a [manual fallback](#switch-between-spp-and-ble).
No companion APK or screen sharing is needed. This requires the **HUD Link**
feature in Waze Mod.

![Test turn showing 300 m, Đường Lê Lợi, two selected lanes, a limit of 60 and a speed of 48](images/road-relay-demo.png)

![Roundabout exit, Vietnamese street name, speed change and overspeed warning](images/hud-alert.png)

![WazeHUD traffic icon, a seven-minute delay and the following maneuver](images/hud-traffic.png)

![No-passing zone with the remaining distance and a second alert](images/hud-zone.png)

[View all eight 480 × 320 previews](images/hud-vietnamese.png). These use
synthetic HLP messages. The HUD uses Vietnamese for all built-in text.
Street names and custom titles stay as supplied by the phone. The Bluetooth
device name remains `WazeHUD`.

## ESP32 WazeHUD port

The port follows [quangdo92/waze-hud at d23dc5b](https://github.com/quangdo92/waze-hud/tree/d23dc5b8662eb0850578e52705e37c5a290351a5).
It keeps the four LVGL panels, the Linux framebuffer, the CYW43012
and BlueZ. The ESP32 panel driver, GPIO selection, touch gestures and Wi-Fi
firmware updater are specific to the ESP32 and are excluded. Yocto builds the
application and its icons from `meta-app` without the ESP32 checkout.

The [port notice](../meta-app/recipes-apps/bb-nav/files/wazehud/NOTICE)
records the source and changes. The WazeHUD components use GPL version 3.
The recipe also includes MIT components such as LVGL. The installed notice
and license are in `/usr/share/bb-nav/`.

## Connect the phone

Use the **Waze Mod navigation app** on the phone. The
[community page](https://wazemod.io.vn/community) lists firmware for HUD
hardware. Its **Tải APK Waze Mod** link opens the
[app download section](https://wazemod.io.vn/#download). If you installed
the DUAL edition, open the modded copy. The separate WazeHUD display app
serves as another receiver.

### Pair WazeHUD for Classic SPP

Park first. Boot the [new kernel and root filesystem](#build-and-install)
together. The earlier SD kernel had RFCOMM disabled. Copying the app
alone cannot enable SPP. The CYW43012 still uses the Chapter 6 firmware.

1. On the board over SSH, check that the HUD registered its profile.

   ```sh
   cat /etc/bb-nav/transport
   sudo /etc/init.d/bb-nav status
   sudo cat /run/bb-nav.log
   sudo bluetoothctl show
   ```

   Expect `spp`, a running process, `SPP: đã đăng ký WazeHUD`,
   `Powered: yes` and the Serial Port UUID beginning with `00001101`.
   While SPP is selected, the HUD does not send BLE advertisements.

2. Run `sudo bluetoothctl` on the board. Keep the interactive terminal open
   through pairing. Enter these commands at its prompt. If an agent is
   already registered, use `agent off` before choosing `KeyboardDisplay`.

   ```text
   agent KeyboardDisplay
   default-agent
   pairable on
   discoverable-timeout 120
   discoverable on
   ```

3. In **Android Settings → Bluetooth → Pair new device**, choose **WazeHUD**.
   Compare the numbers in Android and the SSH terminal. Confirm both only
   if they match. Accept the Serial Port service prompt for your phone.
   Use `devices Paired` in bluetoothctl to identify your phone. Replace
   `PHONE_ADDRESS` below with that phone's address. Trusting it allows
   reconnection without a new prompt. Close the pairing window afterward.

   ```text
   devices Paired
   trust PHONE_ADDRESS
   discoverable off
   pairable off
   quit
   ```

4. In Waze Mod, open **Mod Settings → Devices → HUD Link → HUD WazeMod**.
   Allow **Thiết bị lân cận** (Nearby devices). Under **HUD WazeMod qua
   Bluetooth**, turn on **Bật HUD WazeMod**, set **Transport** to
   **Classic SPP** and choose **Chọn thiết bị → WazeHUD**.
5. Tap **Kết nối** and start a route. Pairing alone does not open the serial
   stream. Check **Chi tiết kỹ thuật** if the connection fails. The display
   shows **Đang chờ dữ liệu từ Waze** until state frames arrive.

### Switch between SPP and BLE

If SPP fails, disconnect in Waze Mod. On the new image, run on the board

```sh
echo ble | sudo tee /etc/bb-nav/transport
sudo /etc/init.d/bb-nav restart
```

Select **Transport → BLE GATT** in Waze Mod and scan using **Chọn thiết bị**.
Choose **WazeHUD** and tap **Kết nối**. BLE does not require prior Android
pairing. It accepts writes without a PIN, so use it in a trusted environment.
To restore Classic SPP, disconnect and run

```sh
echo spp | sudo tee /etc/bb-nav/transport
sudo /etc/init.d/bb-nav restart
```

Reselect **Classic SPP** in Waze Mod. The file persists across reboots.
One transport runs at a time. A link failure does not silently switch
the HUD to the unauthenticated BLE service.

### Navigation panels

| Panel | What the phone supplies |
| --- | --- |
| Hướng đi | Maneuver, distance, exit and next street with the current street as fallback. The header can show the following turn. |
| Làn đường | Up to 12 lanes with mint arrows for the recommended directions. Remaining distance and minutes appear in the header. |
| Biển báo | Current speed limit and highest priority alert. The HUD shows a WazeHUD icon when available, plus text and distance. |
| Tốc độ | Speed in km/h. Red indicates speed above the limit plus the configured offset. With no known limit the phone's `over` flag controls the color. |

A new lane row replaces the previous one immediately. During a gap the HUD
retains the row for up to 15 seconds of movement at 25 km/h or faster.
The timer pauses at lower speeds. A different maneuver, invalid row, route
end, session change or three seconds without a fresh state clears the row.
When no lanes are available, **PHÍA TRƯỚC** can show the next alert.

The decoder ranks up to four distinct entries from `alrs`. Speed reductions
and prohibitions take priority. It uses `alr` when the list has no valid
entries. Traffic severity and delay come from Waze. In Vietnam, `avg`
indicates a no-passing zone. The display can show metres left and progress
through the zone. A missing speed appears as **--** and a stop as **0**.
The board has no independent GPS or traffic detection.

## Build and install

Check [shield wiring and eMMC restrictions](SHIELD.md#before-attaching-the-shield)
before applying power. This LCD needed **5 V at P1**. The standalone UART5
configuration uses the SD LCD boot path with S2 released. Leave shared eMMC
pins unchanged. See [UART5 setup](SHIELD.md#bluetooth-on-standalone-uart5).

On the build host, follow [project setup](PROJECT_SETUP.md), then run

```bash
cd "${BB_WORKSPACE:-$HOME/yocto_build_kas}"
kas build bb_personal_proj/kas/kas-beaglebone-black.yml
deploy=build/tmp/deploy/images/beaglebone-yocto
ls -lh "$deploy"/core-image-minimal-*.rootfs.wic
```

The image includes the shield and the HUD from [meta-app](../meta-app).
Follow the [card guide](SD_CARD.md) using the same deploy directory for
every artifact. Writing a card erases the chosen disk.

## Automatic startup

In runlevels 2 through 5, SysV starts the system bus, BlueZ and
`S98bb-shield` in that order.
`S99bb-nav` then starts a [background readiness check](../meta-app/recipes-apps/bb-nav/files/bb-nav-wait).
It waits for all three conditions before launching the HUD.

1. The ILI9486 is registered as `/dev/fb0` at 480 × 320 with 32 bits per
   pixel, and `/dev/tty2` exists.
2. `hci0` belongs to UART5 and BlueZ reports `Adapter1.Powered=true`.
3. For SPP, BlueZ exposes `org.bluez.ProfileManager1` at `/org/bluez`.
   For BLE, it exposes `org.bluez.GattManager1` on `hci0`.

The check retries every two seconds while a dependency is missing. If
UART5 exists and `hci0` is absent, the launcher asks `bb-shield` to retry
attachment once. USB networking and login can finish while the HUD waits.
The phone can connect after the LCD shows **Đang chờ điện thoại**.

```sh
sudo /etc/init.d/bb-nav status
sudo cat /run/bb-nav.log
```

The service reports `waiting` until it launches `bb-nav`. The log records
each change in the wait reason. A second `start` keeps the same process.
`stop` cancels a pending launch or stops the HUD and restores the console.

Use `sudo /etc/init.d/bb-nav restart` to repeat the checks.

## Adjust the display from Waze Mod

When Waze Mod includes `device_config` in its `hi.caps` list, the board
publishes eleven controls. Navigation also works with a phone that omits
this capability.

| Controls | Effect |
| --- | --- |
| Label, show ETA | Set the Dẫn đường Waze title and choose whether to show arrival time. The Bluetooth name stays `WazeHUD`. |
| Mirror HUD, rotate display, invert color | Reflect the display horizontally for a windshield, turn it 180° or invert RGB values. All three default to off. |
| Horizontal and vertical offset | Shift the frame by up to 20 pixels horizontally or 5 vertically. Edges can be clipped. |
| Overspeed offset | Set the warning threshold from 10 km/h below to 5 km/h above the phone's limit. The default is zero. |
| Brightness, fixed brightness, theme | Set brightness from 10 to 100 percent in steps of five and choose Auto, Day or Night. |

With Auto and fixed brightness off, the HUD uses the phone's `unix` and `tz`
to fade up from 05:00 to 06:00 and down from 17:30 to 19:00. It adjusts
rendered pixels. The BBB shield has no software backlight control.

Tap **Áp dụng** to commit all controls. The board checks the revision,
field count, types and ranges and rejects duplicate or missing fields.
The settings file at `/var/lib/bb-nav/settings.json` also accepts the
previous five-field format.

## Test without the LCD

On an image with the updated `bb-nav`, use SSH to run the same WazeHUD
service in the foreground. This skips LVGL, the console, and the framebuffer.
The normal boot service still waits for the display. Stop it first so only
one process registers the HUD. Keep the shield wiring unchanged.

```sh
sudo /etc/init.d/bb-nav stop
sudo env BB_NAV_SETTINGS=/run/bb-nav-test.json /usr/bin/bb-nav --spp --headless
```

The foreground command defaults to SPP. Use `--ble` in place of `--spp`
for a BLE test. The service reads the transport file on startup.
Follow [Connect the phone](#connect-the-phone) after the first message.

| Terminal output | What it confirms |
| --- | --- |
| `SPP: đã đăng ký WazeHUD` | BlueZ accepted the serial profile. |
| `SPP: đã kết nối` | BlueZ passed an authenticated RFCOMM socket to the HUD. |
| `BLE: đang quảng bá WazeHUD` | BlueZ accepted the GATT service and advertising instance. |
| `GATT: đã đăng ký thông báo` | A client subscribed to notifications. |
| `HLP/1: đã nhận hi` | The receiver parsed the client's hello. |
| `HLP/1: đã nhận … bản tin dữ liệu` | The receiver accepted snapshots. It prints a count on the first frame, every 40 frames and after a gap. |
| `HLP/1: mất tín hiệu` | Three seconds passed without a fresh snapshot. |

The counters omit street names and route details. Test settings in `/run`
disappear on reboot. Press Ctrl+C to stop the test. Use
`sudo /etc/init.d/bb-nav start` to resume the normal display service.

## Diagnose a connection

### Classic SPP

Check `sudo btmgmt --timeout 2 info` for `br/edr` in **current settings**.
Run `zcat /proc/config.gz | grep BT_RFCOMM` and check for
`CONFIG_BT_RFCOMM=y`. The TTY option can remain off. Check the phone
with `sudo bluetoothctl info PHONE_ADDRESS` for `Paired: yes` and
`Trusted: yes`. If you installed a new root filesystem and the phone
remembers a previous pairing, forget WazeHUD in Android and pair again.
If there is no powered controller, check [UART5](SHIELD.md#bluetooth-on-standalone-uart5)
first. Neither transport can work without it.

### BLE fallback

To check the phone radio separately, open [nRF Connect for Mobile](https://play.google.com/store/apps/details?id=no.nordicsemi.android.mcp)
and use **Scanner → Scan**. Look for **WazeHUD** or the HLP service UUID
below. Stop the scan and leave it disconnected before trying Waze Mod.
If the HUD appears here but the app has no HUD Link menu, check the installed
app name and version. The [Android HUD Link guide](https://wazemod.io.vn/en/tai-lieu/esp32/android-hud-link)
describes the permissions and in-app device picker.

On older installations, reselect the device if the phone cached the
previous name. The live advertisement contains the name **WazeHUD** and
the full service UUID together. Check `btmgmt advinfo` for the kernel
advertising instance. The D-Bus advertising count in `bluetoothctl show`
can be zero because the HUD uses the BlueZ management API directly for
this packet. A controller failure with code `0x3e` occurs before HLP
negotiation. Inspect the BLE link first in that case.

BlueZ runs in dual mode (`ControllerMode=dual`). It sets the BLE advertising interval
to 100–120 ms in [main.conf](../meta-app/recipes-apps/bb-nav/files/main.conf).
The previous 1,280 ms interval gave the phone fewer opportunities to detect
the board in a short scan. These defaults apply to all advertisements on
this controller unless overridden.

Run these commands on a board booted from the navigation image.

```sh
sudo /etc/init.d/bb-shield status
sudo bluetoothctl show
sudo btmgmt advinfo
sudo /etc/init.d/bb-nav status
sudo btmgmt con
```

| Symptom | Check |
| --- | --- |
| Bluetooth chưa sẵn sàng | Look for `fb0`, `hci0` and a powered adapter. If the controller is missing, check `dmesg` and `/run/bb-shield-bt.log`. Try `sudo /etc/init.d/bb-shield start` and then `sudo /etc/init.d/bb-nav restart`. |
| Phone cannot find the board | Check the advertising instance, Nearby devices permission and BLE picker. Disconnect any other test client. |
| Name visible but connection drops | Check `sudo btmon` during one connection attempt. A timeout before service discovery points to the BLE link. Confirm the phone is close and retry. Traces can contain route details, so keep them private. |
| Đang chờ dữ liệu từ Waze | Check [Android HUD Link status](https://wazemod.io.vn/en/tai-lieu/esp32/android-hud-link) and ensure the service is enabled. |
| LCD remains dark | Verify P1 power, the shield boot path and a 480 × 320 XRGB8888 framebuffer. |

Use `sudo /etc/init.d/bb-nav stop` or `sudo /etc/init.d/bb-nav start` to
control the installed service.

## Bench results

The Classic SPP test uses a private D-Bus and connected stream sockets.
It covers profile registration, rejecting unrelated callers and a second
phone, HLP messages, settings, reconnects and profile release. Real Android
pairing and a sustained SPP session on the CYW43012 still need verification.

The following hardware observations predate the ESP32 port. The CYW43012 transmitted the name and service in one 30-byte advertisement
with an empty scan response. A Linux BLE client read the capabilities,
received the declaration and setting definitions, checked the pong and
sent three navigation frames. A framebuffer checksum during this test
matched the rendered turn fixture. Connection attempts were intermittent.
The Android phone found WazeHUD but the board reported controller error
`0x3e` before any ATT messages on repeated attempts. A stable Android
session and a long-running keepalive test remain unverified.

## Protocol and tests

The [receiver](../meta-app/recipes-apps/bb-nav/files/main.c) registers an
authenticated, authorized BlueZ `Profile1` server with the standard Serial
Port UUID `00001101-0000-1000-8000-00805f9b34fb`. BlueZ publishes its SDP
record and passes one RFCOMM stream to the HUD. The HUD sends `dev`
with `transport=spp` and requests 8 Hz. Both modes use the same HLP/1
decoder, settings, keepalive and LVGL rendering. The service does not
need an RFCOMM TTY or a second UART.

The [advertiser](../meta-app/recipes-apps/bb-nav/files/advert.c) follows
the [ESP32 BLE example](https://wazemod.io.vn/tai-lieu/esp32/vi-du-esp32-ble).
It puts the flags, full local name and complete 128-bit UUID into one
30-byte connectable advertisement. The kernel resumes advertising on
disconnect. BlueZ handles GATT, the client subscription and the ATT MTU.

The [receiver](../meta-app/recipes-apps/bb-nav/files/main.c) registers a
BlueZ GATT service on hci0. Its UUID is `8a7e0001-4d6e-4c48-9a9d-484c504c0001`.
With the same suffix, `8a7e0002` accepts acknowledged phone writes and
`8a7e0003` sends notifications to the phone. The read-only
`8a7e0004` characteristic reports BLE and a 512-byte frame limit.
The notification socket uses the negotiated MTU minus three bytes.
The fallback path starts at 20 bytes. The receiver allows 150 ms for
MTU negotiation after subscription, then sends `dev` requesting 4 Hz,
including `lan`, `alrs`, `alrS`, `alrM` and `rm`. Exact remaining metres
take precedence over the legacy `rkm` value.
The [HLP/1 parser](../meta-app/recipes-apps/bb-nav/files/hlp.c) handles
fragmented UTF-8 JSON lines up to 512 bytes including LF, session changes,
`ping` / `pong`, snapshots and `bye`. See the
[HLP/1 specification](https://wazemod.io.vn/en/tai-lieu/esp32/giao-thuc-hlp-v1).

To exercise the BLE fallback with the phone disconnected, select `ble` and run the following
from `bb_personal_proj` on a second Linux computer with BLE. Substitute the
address from the board's `bluetoothctl show`. This displays test data for
five seconds.

```bash
python3 -m venv /tmp/hud-client
/tmp/hud-client/bin/pip install bleak
/tmp/hud-client/bin/python tests/navigation/ble.py BOARD_BLE_ADDRESS --fixture turn --seconds 5
```

To test offline after a Yocto build, install the host development packages
for GLib, BlueZ, json-c and FreeType, plus CMake, Ninja, pkg-config, a C/C++ compiler,
Liberation fonts, dbus-run-session, python3-dbus, python3-gi and python3-pil.
Run from `bb_personal_proj` with the unpacked LVGL 9.2.2 source.

```bash
lvgl=$(realpath ../build/tmp/work/cortex*/bb-nav/1.0/nav/lvgl-9.2.2)
build=$(mktemp -d)
cmake -G Ninja -S meta-app/recipes-apps/bb-nav/files -B "$build" -DLVGL_DIR="$lvgl"
cmake --build "$build"
export BB_NAV_FONT=/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf
tests/navigation/check.sh "$build"
"$build/bb-nav" --render tests/navigation/traffic.jsonl "$build/traffic.ppm"
```

The offline test substitutes BlueZ on a private D-Bus and renders to memory.
The [startup test](../tests/navigation/startup.py) delays the display, UART5,
BlueZ, power and profile registration, then checks start, stop and restart.
The [SPP test](../tests/navigation/spp.py) passes real file descriptors over D-Bus
and checks reconnects and HLP framing. The [BLE test](../tests/navigation/transport.py)
checks the advertising bytes, capabilities reads, MTUs 23 and 247,
settings negotiation and fragmented writes. The rest of the suite covers
timestamp rollover, lane timing, alert priority, recovery and the four panels.
It also compares mirror, rotation and inversion against the original pixels. Open `$build/traffic.ppm`
to inspect an example. A real phone and radio are still needed to test the link.

## Refresh the WazeHUD icons

This optional step uses the local ESP32 source at the revision above.
Run it from `bb_personal_proj` when updating the icon bank. The host
exporter converts the 44 × 44 RGB565 icons and alpha masks to LVGL BGRA
pixels. A 76-byte index maps HLP alert codes to the 65 imported entries.

```bash
# Set WAZE_HUD_SRC to the upstream checkout at the pinned revision.
esp="${WAZE_HUD_SRC:?Set WAZE_HUD_SRC to the upstream checkout}/main"
tmp=$(mktemp -d)
c++ -std=c++17 -I"$esp" tools/export-wazehud-icons.cpp \
    "$esp/assets/generated_assets.cpp" -o "$tmp/export-icons"
"$tmp/export-icons" > "$tmp/alerts.bgra" && \
    cp "$tmp/alerts.bgra" meta-app/recipes-apps/bb-nav/files/wazehud/
```

Rebuild the image after changing the icons.
