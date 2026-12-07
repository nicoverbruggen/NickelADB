#!/bin/sh
# Taps the reader's screen through ADB.
#
# Usage: scripts/kobo-tap.sh X Y [HOLD_MS]
#
# X and Y are screen pixels in the current portrait orientation, as in a
# screenshot from kobo-screenshot.sh. HOLD_MS is how long the finger stays
# down (default 80). A long press needs about 1500.
#
# KOBO_TOUCH_MAP selects how screen pixels become touch coordinates:
#   swap  touch x = Y, touch y = WIDTH - X (default; measured on a Clara BW
#         with firmware 4.46)
#   none  touch x = X, touch y = Y
# Use kobo-touch-log.sh to see what a real tap reports on another model.
#
# The events copy what a cyttsp5_mt touchscreen sends for a one-finger tap.
# A panel with another driver may need a different sequence; compare it
# with kobo-touch-log.sh first.
set -eu
here=$(dirname "$0")
. "$here/kobo-touch.sh"

if [ $# -lt 2 ]; then
    echo "Usage: $0 X Y [HOLD_MS]" >&2
    exit 2
fi
x=$1
y=$2
hold=${3:-80}

width=$(kobo_adb shell cat /sys/class/graphics/fb0/modes </dev/null | tr -d '\r' | head -n 1 \
    | sed -n 's/^[A-Z]*:\([0-9]*\)x.*/\1/p')
case ${KOBO_TOUCH_MAP:-swap} in
    swap)
        [ -n "$width" ] || { echo "Cannot read the screen width" >&2; exit 1; }
        tx=$y
        ty=$(( width - x ))
        ;;
    none)
        tx=$x
        ty=$y
        ;;
    *)
        echo "Unknown KOBO_TOUCH_MAP: ${KOBO_TOUCH_MAP}" >&2
        exit 2
        ;;
esac

device=$(kobo_touch_device)
[ -n "$device" ] || { echo "No touchscreen found" >&2; exit 1; }

# EV_KEY 1, EV_ABS 3, EV_SYN 0. BTN_TOOL_FINGER 325, BTN_TOUCH 330.
down=$(
    kobo_event 1 325 1
    kobo_event 1 330 1
    kobo_event 3 57 0      # ABS_MT_TRACKING_ID
    kobo_event 3 59 0      # ABS_MT_DISTANCE
    kobo_event 3 53 "$tx"  # ABS_MT_POSITION_X
    kobo_event 3 54 "$ty"  # ABS_MT_POSITION_Y
    kobo_event 3 58 1      # ABS_MT_PRESSURE
    kobo_event 3 0 "$tx"   # ABS_X
    kobo_event 3 1 "$ty"   # ABS_Y
    kobo_event 3 24 1024   # ABS_PRESSURE
    kobo_event 3 48 0      # ABS_MT_TOUCH_MAJOR
    kobo_event 3 49 0      # ABS_MT_TOUCH_MINOR
    kobo_event 3 52 0      # ABS_MT_ORIENTATION
    kobo_event 0 2 0       # SYN_MT_REPORT
    kobo_event 0 0 0       # SYN_REPORT
)
up=$(
    kobo_event 3 0 "$tx"
    kobo_event 3 1 "$ty"
    kobo_event 3 24 0
    kobo_event 1 330 0
    kobo_event 1 325 0
    kobo_event 0 0 0
)
kobo_adb shell "printf '$down' > /dev/input/$device; usleep $(( hold * 1000 )); printf '$up' > /dev/input/$device" </dev/null
