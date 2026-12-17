# Source archive and third-party materials

[Project reference](PROJECT_REFERENCE.md) · [Build instructions](PROJECT_SETUP.md)

The 17 December 2026 source snapshot includes the Kas definition, both
Yocto layers, SD tools, HUD application, test fixtures and guides. It
excludes Git history, prebuilt images, local account data, radio firmware,
schematics, phone screenshots, downloaded SDK notes, packet captures and
a host-specific USB helper. The original development checkout retains
those tracked materials.

## Before building from the snapshot

1. Obtain an authorized copy of the CYW43012C0 patch used in the original
   Chapter 6 project, `chap6_enable_LCD_and_Bluetooth_sheild/bcm43xx.hcd`.
   The [firmware recipe](../meta-bb-custom/recipes-connectivity/cyw43012-firmware/cyw43012-firmware_1.0.bb)
   declares `LICENSE = "CLOSED"`. The full board build requires this file.
   To install a local copy, set `FW` to its absolute path and run from
   the checkout root.

   ```sh
   (
       set -eu
       file=meta-bb-custom/recipes-connectivity/cyw43012-firmware/files/bcm43xx.hcd
       expected=39b4d63b1ba0c46a773d39e4b2f2d06f7e2a2fe431b85c58348a088772b9a045
       test "$(sha256sum < "${FW:?Set FW to the patch path}" | cut -d' ' -f1)" = "$expected"
       install -Dm0644 "$FW" "$file"
   )
   ```

   The reference file is 79,743 bytes and matched the local Cypress
   `a2dp_offload_test_binary.hcd` byte for byte. The recipe installs it as
   `/lib/firmware/brcm/BCM.ti,am335x-bone-black.hcd`. The checksum identifies
   the test binary only. Its suitability for a stable HUD link remains open.

2. [Configure a private password](USER_ACCOUNTS.md#configure-a-password-for-new-images)
   for `debian`. The exported recipe clears the development password.
   Without a local password hash both password logins stay locked.
3. Follow the [Kas build guide](PROJECT_SETUP.md). The
   [application tests](NAVIGATION.md#protocol-and-tests) can also run on a
   Linux host with unpacked LVGL 9.2.2, without a board or radio patch.

## Source and licenses

- The [WazeHUD adaptation](https://github.com/quangdo92/waze-hud/tree/d23dc5b8662eb0850578e52705e37c5a290351a5)
  includes HLP handling, rendering behavior and converted alert icons.
  Preserve its [NOTICE](../meta-app/recipes-apps/bb-nav/files/wazehud/NOTICE),
  [GPLv3 text](../meta-app/recipes-apps/bb-nav/files/wazehud/LICENSE),
  [icon converter](../tools/export-wazehud-icons.cpp) and
  [regeneration instructions](NAVIGATION.md#refresh-the-wazehud-icons).
- The [application recipe](../meta-app/recipes-apps/bb-nav/bb-nav_1.0.bb)
  lists `GPL-3.0-only & MIT`. The recipe downloads LVGL separately.
  Retain file-level license notices. No repository-wide license was added.
  Review the original contributions, third-party sources and any required
  corresponding source before distribution. See
  [GitHub's repository licensing guide](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/customizing-your-repository/licensing-a-repository).
- The hardware references were `BB_sheild.PDF`,
  `3.5inch-RPi-LCD-A-Schematic.pdf`, `630-90657-01_CYW943012M2IPA1_REV4.0.pdf`
  and `Display.pdf`. Redistribution permissions were not established.
  See the [LCD vendor reference](https://www.lcdwiki.com/3.5inch_RPi_Display)
  and the [shield pin table](SHIELD.md#connections).

## Publication checklist

- Use a **new repository** initialized from the unpacked source snapshot.
  Keep the original repository private. Its commits include old development
  credentials, phone images, downloaded materials, firmware, drawings and
  author metadata. Adding ignore rules does not remove tracked files or history.
- Change any reused development password. If credentials were shared, follow
  [GitHub's guidance on exposed data](https://docs.github.com/en/authentication/keeping-your-account-and-data-secure/removing-sensitive-data-from-a-repository).
- Review the files, licenses and rendered screenshots before publishing.
  Keep the local password include, firmware and built disk images out of Git.
  Confirm `git status --short --ignored` shows restored local inputs as ignored.
- Describe the release as an archived BeagleBone prototype. The last private
  build and its [test results](PROJECT_REFERENCE.md) predate the removal
  of the default password from the export. A full build of the sanitized
  source and a Raspberry Pi port have not been verified.
