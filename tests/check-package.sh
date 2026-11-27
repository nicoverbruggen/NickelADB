#!/bin/sh
set -eu
archive=${1:-build/KoboRoot.tgz}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tar -xzf "$archive" -C "$tmp"
app="$tmp/usr/local/Kobo/wired-adb"
test -s "$tmp/usr/local/Kobo/imageformats/libnickeladb.so"
test -x "$app/adbd"
test -x "$app/storage-handoff.sh"
test -f "$tmp/mnt/onboard/.adds/nickel-adb/uninstall"
test ! -e "$tmp/mnt/onboard/.adds/nickel-adb/enabled"
cmp wired-adb.sh "$app/wired-adb.sh"
cmp storage-handoff.sh "$app/storage-handoff.sh"
sh -n "$app/wired-adb.sh"
sh -n "$app/storage-handoff.sh"
# On a runner without USB gadget endpoints, the ARM daemon must exit on startup.
if [ -e /dev/usb-ffs/adb/ep0 ]; then
    echo "Run this test on a host without ADB gadget endpoints." >&2
    exit 1
fi
status=0
timeout 5 qemu-arm "$app/adbd" > "$tmp/log" 2>&1 || status=$?
test "$status" -eq 1
grep -F '/dev/usb-ffs/adb/ep0' "$tmp/log"
