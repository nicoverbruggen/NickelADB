# Changelog

## v0.2

- On firmware 4.46.23852, tap the USB debugging icon beside the clock to check the connection, switch ADB on or off, or reopen Kobo’s storage prompt when a USB data cable is connected.
- Report the reader's model to the ADB host, as Nickel names it. `adb devices -l` showed every reader as a Nexus 4.

## v0.1

- Provide wired ADB shell and file transfers on compatible Kobo readers running firmware 4.x.
- Restore the wired ADB connection after unplugging and reconnecting the cable.
- Mount configfs automatically when the firmware leaves it unmounted.
- Support ADB during and after USB storage when the kernel supports both USB functions and the reader exports a single FAT user partition.
- Restore missing ADB runtime files when the plugin is re-enabled.
- Set up a terminal for ADB shell when Nickel boots without devpts.
- Accept USB zero-length packets between reads during file transfers.
