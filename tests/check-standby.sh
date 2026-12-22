#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
c++ -std=c++11 -Wall -Wextra -Werror tests/check-standby.cc -o "$tmp/check"
(touch "$tmp/ready" && cd "$tmp" && ./check)

# Exercise the helper's discovery against live attributes in a fake sysfs.
sed -n '/^if .*\/sys\/class\/udc\/.*\/state.*then$/,/^fi$/p' wired-adb.sh |
    sed 's|/sys/class|$tmp/sys|g' > "$tmp/discover"
udc=controller
run=$tmp/run
usb=$tmp/sys/power_supply/usbpwr
port=$tmp/sys/extcon/extcon0/cable.0
mkdir -p "$run" "$tmp/sys/udc/$udc" "$usb" "$port"
echo USB > "$usb/type"
echo 2 > "$usb/online"
echo USB_HOST > "$port/name"
echo 0 > "$port/state"
. "$tmp/discover"
test ! -L "$run/controller-state"
echo suspended > "$tmp/sys/udc/$udc/state"
. "$tmp/discover"
test "$(cat "$run/controller-state")" = suspended
test "$(cat "$run/cable-state")" = 2
echo 0 > "$usb/online"
test "$(cat "$run/cable-state")" = 0
rm "$run/controller-state" "$run/cable-state"
echo USB > "$port/name"
echo 1 > "$port/state"
. "$tmp/discover"
test "$(cat "$run/cable-state")" = 1
echo 0 > "$port/state"
test "$(cat "$run/cable-state")" = 0
