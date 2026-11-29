#!/bin/sh
set -eu
archive=${1:-build/KoboRoot.tgz}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
tar -xzf "$archive" -C "$tmp"
daemon=$(dirname "$archive")/adbd
expected='./mnt/onboard/.adds/nickel-adb/uninstall
./usr/local/Kobo/imageformats/libnickeladb.so'
test "$(tar -tzf "$archive" | LC_ALL=C sort)" = "$expected"
test -s "$tmp/usr/local/Kobo/imageformats/libnickeladb.so"
test -x "$daemon"
sh -n wired-adb.sh
sh -n storage-handoff.sh
# On a runner without USB gadget endpoints, the ARM daemon must exit on startup.
if [ -e /dev/usb-ffs/adb/ep0 ]; then
    echo "Run this test on a host without ADB gadget endpoints." >&2
    exit 1
fi
# The daemon needs the three values it reports in its connect banner.
status=0
timeout 5 qemu-arm "$daemon" > "$tmp/log" 2>&1 || status=$?
test "$status" -eq 2
grep -F 'usage:' "$tmp/log"
status=0
timeout 5 qemu-arm "$daemon" io 'Kobo Libra 2' io > "$tmp/log" 2>&1 || status=$?
test "$status" -eq 1
grep -F '/dev/usb-ffs/adb/ep0' "$tmp/log"
