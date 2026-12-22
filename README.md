# NickelADB

NickelADB gives you a root shell and file transfers over a USB cable on compatible Kobo firmware 4.x readers. You run `adb` on your computer. The mod runs the device-side daemon (`adbd`) on the Kobo. Connect only a trusted computer.

The reader grants shell access without a pairing prompt. ADB accepts connections over USB only. Programs you run through the shell can use the reader's Wi-Fi.

> [!IMPORTANT]
> **Kobo OS 6 has built-in USB ADB.** Skip the NickelADB installation. Connect in USB storage mode and create an empty file named `.kobo/adb-enabled` on the reader’s USB volume. Safely eject, unplug and restart the reader. Reconnect with a USB data cable and stay on the Home screen. Run `adb -d shell id` on your computer to check the connection. To turn ADB off, delete `.kobo/adb-enabled` and restart.

## Get ADB on your computer

If `adb version` already works, use that copy. Android Studio is optional.

- On **macOS with Homebrew**, run `brew install --cask android-platform-tools`. This installs Google's command-line bundle and puts `adb` on your path. [Homebrew package](https://formulae.brew.sh/cask/android-platform-tools)
- For **macOS, Windows or Linux**, download the SDK Platform-Tools ZIP for your OS and extract it. From the extracted `platform-tools` directory, run `./adb version` on Mac or Linux, or `./adb.exe version` in Windows PowerShell. Use that same prefix for the commands below, or add the directory to your `PATH`. [Google's standalone Platform-Tools downloads](https://developer.android.com/tools/releases/platform-tools#downloads)
- On **Debian**, run `sudo apt install adb` to install the separately packaged client and its dependencies. [Debian adb package](https://packages.debian.org/stable/adb)

## Install and connect on firmware 4.x

1. Connect the reader in normal USB storage mode. Copy `KoboRoot.tgz` from the release, CI artifact or your local build into the reader's `.kobo/` directory.
2. On the reader's USB volume, create an empty file named `.adds/nickel-adb/enabled`. Create the parent directories if needed. On a Mac where the reader is mounted as `KOBOeReader`, run `mkdir -p /Volumes/KOBOeReader/.adds/nickel-adb` and `touch /Volumes/KOBOeReader/.adds/nickel-adb/enabled`.
3. Safely eject, unplug and let the update finish. The mod checks the enable file at startup. If you added it after installation, restart the reader.
4. Once Home appears, reconnect with a USB data cable. **Dismiss the Kobo's storage prompt to keep ADB active.** Run `adb -d get-state` on your computer. The expected response is `device`.

## Use the connection

On compatible firmware 4.x readers starting with 4.23.15505, tap the ADB icon beside the clock to open **USB debugging**. The icon dims when ADB has no USB connection. A solid icon means a computer has configured the USB connection and the ADB daemon is ready. A slash means debugging is off. Use the switch to turn debugging off or back on. Turning it off closes open ADB shells. The reader remembers the setting after a restart. Eject USB storage before changing it. If Nickel exposes the storage confirmation controls, the panel also offers **Connect to computer…**. Attach a USB data cable and tap it to reopen the Kobo storage prompt. Choose **Connect** to share files or **Cancel** to keep reading. The [Tabler USB icon](https://tabler.io/icons/icon/usb) uses the MIT license. Google’s [Material ADB notification icon](https://github.com/google/material-design-icons/blob/master/src/notification/adb/materialiconsoutlined/24px.svg) uses Apache 2.0.

When Nickel exposes `PowerManager::canSuspend`, NickelADB defers standby during a ready wired session if the USB controller reports a configured connection and the available cable signal agrees. If the computer suspends the USB bus, NickelADB requires a live cable signal to keep the reader awake. It also honors an active `usb_connecting` kernel wakeup source. Unplug the cable after debugging so the reader can return to normal standby.

Run these commands on your computer with one USB debugging device attached. `-d` selects the physical USB device. In an interactive shell, type `exit` to return to your computer.

`adb devices -l` lists the reader model, for example `model:Kobo_Clara_BW`.

```sh
adb -d shell id
adb -d shell
```

NickelADB supports shell commands and file transfer. Kobo firmware has no Android package manager, so `adb install` cannot install APKs.

To try file transfer, start with a local file called `example.txt`. `/mnt/onboard` is the storage you normally see over USB. This example uses `/tmp` for a temporary copy.

```sh
adb -d push example.txt /tmp/nickeladb-example.txt
adb -d pull /tmp/nickeladb-example.txt retrieved.txt
adb -d shell rm /tmp/nickeladb-example.txt
```

### Debugging a mod

- Run `adb -d shell top` to watch CPU use or `adb -d shell logread` to read the system log.
- The `scripts` folder has shell helpers for your computer. They run `adb`, or the binary that `ADB` names. Set `ANDROID_SERIAL` when more than one device is connected.
  - `scripts/kobo-screenshot.sh screen.bmp` saves the screen as a BMP file. It supports 32-bit framebuffers.
  - `scripts/kobo-tap.sh X Y [HOLD_MS]` taps the screen at portrait screen pixels. Hold for about 1500 ms for a long press.
  - `scripts/kobo-power.sh` presses the power button, for example to wake the reader.
  - `scripts/kobo-touch-log.sh [SECONDS]` records real taps and prints their raw touch coordinates.
- The tap helper sends the events of a `cyttsp5_mt` touchscreen, as on the Clara BW. By default, touch x is the screen's y and touch y is the screen width minus x, as measured on a Clara BW with firmware 4.46. Set `KOBO_TOUCH_MAP=none` for a panel whose touch coordinates match the screen. On another model, record a tap with `scripts/kobo-touch-log.sh` and compare it with the screenshot first.

## Compatibility

NickelADB checks the capabilities of the reader at startup. It requires firmware 4.x, a single available USB device controller, kernel support for configfs USB gadgets and FunctionFS, and the stock USB storage helper. It mounts configfs if firmware has left the standard mount point unused. It leaves a busy controller alone.

## USB storage and removal

If you unplug and reconnect without entering USB storage, open a new ADB shell after reconnecting. Commands and transfers from the previous session are interrupted.

Finish any ADB transfers and exit shells that are using user storage. If you dismissed the storage prompt, unplug and reconnect the cable. Choose **Connect** to switch to USB storage. Safely eject before unplugging. When the kernel supports both USB functions and Nickel exports a single FAT user partition, storage and ADB can share one USB gadget. ADB sessions can disconnect briefly when storage starts or stops. While the computer has the storage volume mounted, Nickel and ADB shells cannot use its files. If the reader uses the stock handoff, unplug and restart with the enable file in place to restore ADB after using storage. If ADB fails to start, check `/tmp/kobo-wired-adb.log` on the reader.

To disable ADB, delete `.adds/nickel-adb/enabled` and restart. The plugin contains its daemon and helper files and restores them on startup when ADB is enabled. Re-enabling the plugin through NickelModManager also restores any missing helper files on the next boot. The package installs a keep-file named `.adds/nickel-adb/uninstall`. To uninstall the plugin and its payload, delete that file, safely eject and restart. Leave the plugin enabled in NickelModManager for this restart so it can perform the removal.

### ADB stalls on macOS after reconnecting or ejecting storage

If `adb devices` lists the reader but shell commands hang, run `adb server-status`. If it reports `usb_backend: LIBADBUSB`, try the native USB backend included in [Android Platform-Tools 37.0.3](https://developer.android.com/tools/releases/platform-tools).

Finish any transfers, safely eject mounted storage and unplug the reader before restarting ADB. Restarting the server interrupts all ADB sessions. Disconnect other ADB devices first.

```sh
adb kill-server
ADB_USB_LEGACY=1 adb start-server
adb server-status
```

Check for `usb_backend: NATIVE`. Reconnect the reader, choose **Cancel** at the storage prompt and run `adb -d shell echo OK`. Repeat the check after the connection has been idle for a minute.

The setting lasts for this server session. To return to the default, follow the same disconnection steps and restart the server with `adb kill-server` followed by `adb start-server`.

## Build from source

With Docker running, run these commands from the repository root. The first build downloads the toolchain and daemon sources. The package is written to `build/KoboRoot.tgz`.

```sh
git submodule update --init
sh build.sh
```

On Linux with `qemu-arm` installed, run `sh tests/check-package.sh` to check the package. Run `sh tests/check-scripts.sh` to check the helpers in `scripts` without a reader. You can also download the built package from the NickelADB artifact in GitHub Actions.
