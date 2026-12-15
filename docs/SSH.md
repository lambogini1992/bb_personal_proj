# OpenSSH over USB Ethernet

[Project guides](README.md) · [USB networking](USB_OTG.md) · [Accounts and sudo](USER_ACCOUNTS.md)

## Enable OpenSSH in Yocto

The build originally failed with `Nothing RPROVIDES 'ssh-server-openssh'`
because BitBake tried to resolve the feature name as a package. The
[image append](../meta-bb-custom/recipes-core/images/core-image-minimal.bbappend)
now uses the [Yocto image feature](https://docs.yoctoproject.org/scarthgap/ref-manual/features.html#image-features)
to select the server. The local gadget and sudo are installed as packages.

```bitbake
IMAGE_FEATURES:append:beaglebone-yocto = " ssh-server-openssh"
IMAGE_INSTALL:append:beaglebone-yocto = " bb-usb-gadget sudo util-linux-lsblk"
```

These lines are already present. After changing recipes, rebuild and
deploy the root filesystem. On the build host, use the `deploy` path
from [project setup](PROJECT_SETUP.md#build-an-image).

```sh
grep -E '^(openssh-sshd|openssh-keygen|sudo) ' "$deploy/core-image-minimal-beaglebone-yocto.rootfs.manifest"
```

## Connect from Linux

Connect the mini-USB cable and [configure the host](USB_OTG.md#connect-the-linux-host).
The board starts `sshd` during SysVinit startup. The first boot can take
longer while the daemon generates its host keys and networking starts.

Before accepting a new key, check the fingerprint from a trusted serial
console on the board.

```sh
sudo ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub
```

Then run on the host, compare the displayed ED25519 fingerprint and
enter the Yocto `debian` password at the prompt.

```sh
ip route get 192.168.7.2
ping -c 4 192.168.7.2
ssh debian@192.168.7.2
```

## Switching between eMMC and SD

Both operating systems can use `192.168.7.2`. They have independent SSH
host keys. A reflash may also generate new keys. A host-key warning can
indicate that the wrong system answered. Stop and verify the running OS,
root device and key fingerprint on the serial console.

Use a separate alias for each verified operating system to avoid replacing
one system's identity every time you switch. Choose the matching command.

```sh
ssh -o HostKeyAlias=bbb-yocto-sd debian@192.168.7.2
```

```sh
ssh -o HostKeyAlias=bbb-debian-emmc debian@192.168.7.2
```

After a verified reflash, inspect the affected entry with
`ssh-keygen -F bbb-yocto-sd`. Only if the old key is obsolete, run
`ssh-keygen -R bbb-yocto-sd` and reconnect using the verified fingerprint.
For a direct IP entry use `192.168.7.2` in place of the alias.
Keep host-key verification enabled. See the
[OpenSSH key management manual](https://man.openbsd.org/ssh-keygen).

## Diagnose login failures

| Host symptom | First check | Next step |
| --- | --- | --- |
| Timeout or no route | `ip route get 192.168.7.2` | Restore the USB address and route using the [gadget guide](USB_OTG.md#verify-the-route). |
| Connection refused | Wait for the first boot to finish. Check the daemon on the board. | Verify the image manifest and server configuration. |
| Host identification changed | Confirm the OS and fingerprint over J1 or USB serial. | Use the correct known-host alias for this OS. |
| `Permission denied, please try again` | Test `debian` on USB serial with the Yocto password. | A failed local login points to [account provisioning](USER_ACCOUNTS.md). If local login works, check the effective SSH settings. |

On the board, collect the following through a console with sudo access.

```sh
sudo /etc/init.d/sshd status
sudo /usr/sbin/sshd -t
sudo /usr/sbin/sshd -T | grep -E '^(passwordauthentication|permitrootlogin|pubkeyauthentication) '
```

If the service is stopped and the configuration check passes,
run `sudo /etc/init.d/sshd start`. A restart may interrupt an active SSH
session. Never paste passwords into command-line arguments or shared logs.
