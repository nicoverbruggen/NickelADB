# Changelog

## Unreleased

- Keep the USB gadget bound when the cable is unplugged so a new ADB session can connect when the cable returns.
- Keep wired ADB available during and after USB storage on the Clara BW running firmware 4.46.23852.
- Embed the wired ADB daemon and helpers so re-enabling the plugin restores missing runtime files.

- Provide USB ADB shell and file transfers on compatible firmware 4 readers.
- Hand the USB controller back to Nickel when the user chooses USB storage.
- Set up a terminal for ADB shell when Nickel boots without devpts.
- Accept USB zero-length packets between reads during file transfers.
