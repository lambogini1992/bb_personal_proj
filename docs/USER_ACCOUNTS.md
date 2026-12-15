# User accounts and sudo

[Project guides](README.md) · [SSH access](SSH.md) · [Power commands](SYSVINIT.md#power-commands)

## Account policy

The [image append](../meta-bb-custom/recipes-core/images/core-image-minimal.bbappend)
uses Yocto's [extrausers class](https://docs.yoctoproject.org/scarthgap/ref-manual/classes.html#extrausers)
for both standard and shield `core-image-minimal` builds.

| Account | Image configuration | Intended use |
| --- | --- | --- |
| `debian` | Local user, home directory `/home/debian`, shell `/bin/sh`, primary group `debian` and supplementary group `sudo` | Serial and SSH login |
| `root` | Password locked by default | Run administrative commands through `sudo` |

The development login is **`debian` / `tmppwd`** on both profiles. The
same password works for serial login, SSH and `sudo`. Anyone with access
to the recipe can read it. Use this default only on an isolated test
board. The Debian installation on eMMC has its own accounts.

## Configure a password for new images

Edit this line in
[core-image-minimal.bbappend](../meta-bb-custom/recipes-core/images/core-image-minimal.bbappend)
to change the development password.

```bitbake
BB_DEBIAN_PASSWORD ?= "tmppwd"
```

Replace `tmppwd` with the desired test password. During the root filesystem
build, OpenSSL generates a salted SHA-512 crypt hash for `extrausers`.
The plaintext setting takes priority over the existing local hash.
The build does not read or update `~/.config/bb-yocto/debian-password`.

For a private password, set `BB_DEBIAN_PASSWORD ?= ""` and use the
[Git-ignored](../.gitignore) file `meta-bb-custom/conf/bb-debian-password.inc`.
An empty setting falls back to the stored hash. If the file or hash is
absent, the account stays locked. To create a new include, run the
following in Bash. The command preserves an existing file.

```bash
cd /home/pta/Documents/bb_build/yocto_build_kas/bb_personal_proj
(
    set -euC
    umask 077
    inc=meta-bb-custom/conf/bb-debian-password.inc
    if [ -e "$inc" ]; then
        echo "Existing account include preserved."
        exit 0
    fi
    hash=$(openssl passwd -6)
    escaped=$(printf '%s' "$hash" | sed 's/\$/\\$/g')
    printf 'BB_DEBIAN_PASSWORD_HASH = "%s"\n' "$escaped" > "$inc"
)
```

Return to the [workspace and build the chosen profile](PROJECT_SETUP.md#build-an-image).
Deploy the updated root filesystem. Copying only the kernel or DTB leaves
the previous account database in place.

## Verify access on the board

Log in over [USB serial](USB_OTG.md#usb-serial-console), [J1](UART0.md)
or [SSH](SSH.md). Check the following commands as `debian`.

```sh
whoami
id
echo "$HOME"
sudo -k
sudo id -u
sudo -l
```

Expect `debian`, membership in `sudo`, home `/home/debian` and the numeric
result `0` from `sudo id -u`. Enter the current user's password when
prompted. The [sudo append](../meta-bb-custom/recipes-extended/sudo/sudo_%25.bbappend)
installs `/etc/sudoers.d/10-bb-admin` with mode `0440` and the rule
`%sudo ALL=(ALL:ALL) ALL`. A sudo group member has full administrative
access after authentication.

Use `passwd` on the board to change the current installation's password.
The change is local to that root filesystem. Reflashing a new image
restores the build-time account settings.

## Issues and solutions

| Symptom | Resolution |
| --- | --- |
| eMMC login works but Yocto rejects the same password | Check the running OS, then use the password associated with this build. Test locally before diagnosing SSH. |
| Recipe password has no effect | Confirm the board booted the new Yocto root filesystem. Check for a build override of `BB_DEBIAN_PASSWORD`. |
| Login fails after editing a hash field | Generate an actual crypt hash and preserve its escaped dollar signs. Check that the build used the intended include. |
| `sudo: not found` | Ensure `sudo` is in `IMAGE_INSTALL` for this target. Check the deployed root filesystem, not just the build configuration. |
| `debian is not in the sudoers file` | Check `id` and the installed sudoers drop-in. After changing group membership, log out and log in again. |
| SSH fails while local login succeeds | Follow the [SSH checks](SSH.md#diagnose-login-failures), starting with the host key and daemon. |
