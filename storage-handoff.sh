#!/bin/sh
# This file temporarily overlays the firmware helper only during a debug session.
# Preserve its arguments and environment (notably ACTION and PRODUCT_ID).
set -eu
base=/usr/local/Kobo/wired-adb
stock=/usr/local/Kobo/udev/usb
/bin/sh "$base/wired-adb.sh" stop
[ ! -d /sys/kernel/config/usb_gadget/kobo_wired_adb ] || exit 1
[ ! "$stock" -ef "$base/storage-handoff.sh" ] || exit 1
exec /bin/sh "$stock" "$@"
