# Changelog

## v0.4

- Keep standby from interrupting wired ADB sessions on older readers such as the Kobo Libra 2. Let the reader enter standby again after you unplug the cable.
- Document how to switch to the native USB backend in Android Platform-Tools 37.0.3 on macOS if ADB commands hang after reconnecting the reader or ejecting USB storage.

## v0.3

- Fix a freeze that could restart the reader when it tried to enter standby with wired ADB connected on Elipsa and Sage devices (devices with an Allwinner CPU).

## v0.2

- Add a USB debugging panel to compatible firmware 4.23.15505 and later 4.x toolbars. Check the connection, switch ADB on or off, and reopen the USB storage prompt on readers that expose its controls.
- Report the reader's model to the ADB host, as Nickel names it. `adb devices -l` showed every reader as a Nexus 4.
- Let ADB reconnect after USB storage eject on readers where Kobo leaves its USB configuration idle. Keep storage mounted if NickelADB cannot start tracking the eject.
- Add scripts for taking screenshots, sending taps and power button presses, and recording touch coordinates from a computer over ADB.

## v0.1

- Provide wired ADB shell and file transfers on compatible Kobo readers running firmware 4.x.
- Restore the wired ADB connection after unplugging and reconnecting the cable.
- Mount configfs automatically when the firmware leaves it unmounted.
- Support ADB during and after USB storage when the kernel supports both USB functions and the reader exports a single FAT user partition.
- Restore missing ADB runtime files when the plugin is re-enabled.
- Set up a terminal for ADB shell when Nickel boots without devpts.
- Accept USB zero-length packets between reads during file transfers.
