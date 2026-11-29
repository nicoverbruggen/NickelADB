# Working on NickelADB

## Compatibility

The quick-settings panel targets Kobo firmware 4.23.15505 and later in the 4.x series. Detect the capabilities each feature needs at runtime, including USB gadget functions, toolbar widgets and layouts, and exported Nickel functions. A tested model or patch version belongs in test results. Do not use it as an allowlist.

Use public Qt widget types or let a firmware factory allocate private Nickel objects. Never guess the size of a private class. When an optional capability is missing, omit the affected control and keep independent features available, including the wired ADB daemon.

For toolbar or USB workflow changes, exercise the same package on multiple firmware 4.x builds with different toolbar layouts. Check opening and dismissing the panel, the debugging switch, and the storage prompt where available. Record the device, firmware, and any hardware behavior that still needs a physical test.
