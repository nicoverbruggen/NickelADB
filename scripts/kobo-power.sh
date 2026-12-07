#!/bin/sh
# Presses the reader's power button through ADB, for example to wake it.
#
# Usage: scripts/kobo-power.sh
#
# KOBO_POWER_DEVICE overrides the event device of the power button. By
# default it is the input device whose name contains "pwrkey" or "power".
set -eu
here=$(dirname "$0")
. "$here/kobo-touch.sh"

device=${KOBO_POWER_DEVICE:-}
if [ -z "$device" ]; then
    device=$(kobo_adb shell cat /proc/bus/input/devices </dev/null | tr -d '\r' | awk '
        /^N: Name=/ { power = tolower($0) ~ /pwrkey|power/ }
        /^H: Handlers=/ && power { for (i = 2; i <= NF; i++) if ($i ~ /^(Handlers=)?event[0-9]+$/) { sub(/^Handlers=/, "", $i); print $i; exit } }
    ')
fi
[ -n "$device" ] || { echo "No power button found; set KOBO_POWER_DEVICE" >&2; exit 1; }

# EV_KEY 1 with KEY_POWER 116, each followed by SYN_REPORT.
press="$(kobo_event 1 116 1)$(kobo_event 0 0 0)"
release="$(kobo_event 1 116 0)$(kobo_event 0 0 0)"
kobo_adb shell "printf '$press' > /dev/input/$device; usleep 100000; printf '$release' > /dev/input/$device" </dev/null
