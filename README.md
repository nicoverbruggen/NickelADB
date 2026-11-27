# NickelADB

NickelADB provides wired ADB on Kobo firmware 4.x. A Qt 5 NickelHook plugin starts a source-built ARM daemon when the enable file exists. Android Platform Tools on the attached computer can run a shell and transfer files. The daemon accepts ADB connections only through the FunctionFS USB endpoints. Commands run through the shell can use the reader's normal network connection.

## Compatibility

The validation targets are Clara BW, Clara Colour and Libra Colour on firmware 4.46. The startup script checks the running system and accepts any firmware 4 model with a single available USB device controller, a mounted configfs gadget tree, working FunctionFS ADB endpoints and the stock USB storage helper. It leaves a busy or ambiguous controller alone. It does not load kernel modules. Seccomp is not required.

The Sage, Elipsa and Elipsa 2E kernel images inspected contain the needed gadget features. The Libra 2, Clara 2E, Clara HD, Forma, Libra H2O and Nia images also contain the FunctionFS gadget function. Whether each stock system has the necessary modules loaded and configfs mounted at startup still needs a hardware test. The older Touch, Glo and Aura families include revisions that lack this function.

## Use

Install `build/KoboRoot.tgz` using the reader's usual update procedure. The archive leaves ADB disabled by default. To enable it, create an empty file named `.adds/nickel-adb/enabled` on the reader's USB volume, safely eject the volume and restart the reader. Keep this marker to enable ADB at subsequent startups.

Connect a trusted computer with a USB data cable. For debugging, dismiss the storage prompt. With one USB debugging device connected, use Android Platform Tools on the computer:

```sh
adb -d shell
adb -d push example.txt /mnt/onboard/example.txt
adb -d pull /mnt/onboard/example.txt retrieved.txt
```

The daemon grants the attached host debugging access without a pairing prompt. Its service list contains shell and file sync. A request such as `adb tcpip 5555` returns a closed-service error. Keep the cable attached to continue using ADB. The session log is `/tmp/kobo-wired-adb.log`.

## USB storage and removal

Finish file transfers and close any ADB shells before choosing **Connect** in Nickel's USB storage prompt. While ADB is active, a temporary bind mount directs the firmware's USB helper through NickelADB. It stops the ADB session, checks that the gadget was released, restores the original helper and calls it with Nickel's arguments and environment. The firmware then owns the USB controller and exports the book partition. After ejecting storage, restart the reader to use ADB again.

To disable ADB, delete `.adds/nickel-adb/enabled` and restart. The package installs a keep-file named `.adds/nickel-adb/uninstall`. To uninstall the plugin and its payload, delete that file, safely eject and restart. Leave the plugin enabled in NickelModManager for this restart so it can perform the removal.

## Build and validation

Clone the repository with its NickelHook submodule (or run `git submodule update --init`), then run `sh build.sh` with Docker running. Docker pulls the pinned public Qt 5 compiler image on the first build. The first build downloads the pinned Android tools sources and Ubuntu Linux port into `build/android-tools`. Subsequent builds can run offline. The script verifies the archives against `adbd-sources.sha256`, applies `usb-transport.patch` and statically links the daemon to avoid depending on the firmware's libc version. The build omits the local network transport and rejects reachable references to socket creation, connect, bind, listen and accept at link time. Internal ADB threads use Unix socket pairs. [Upstream source and hashes](https://github.com/buildroot/buildroot/tree/master/package/android-tools)

On Linux with `qemu-arm` installed, run `sh tests/check-package.sh` to check the archive and verify that the daemon exits if USB endpoints are missing. GitHub Actions builds and checks the firmware 4 package on pushes to `main` or `develop` and on pull requests. Download the NickelADB artifact for the resulting `KoboRoot.tgz`. A `v*` tag publishes the checked artifact when the matching tag section exists in `CHANGELOG.md`.

The top-level `KoboRoot.tgz` is the original hardware-trial package. Its SHA-256 is `28dc05bd15c1a16dbb65fc6d9fc98c75c5f72c9a467cea5e45878e49743a767c`. New builds go to `build/KoboRoot.tgz`.
