#!/bin/sh
# Prints where real taps land on the touchscreen, through ADB.
#
# Usage: scripts/kobo-touch-log.sh [SECONDS]
#
# Tap the reader during the next SECONDS (default 10). Then it prints one
# line for each touch: the raw touch x and y. Compare them with the screen
# position of what you tapped to choose KOBO_TOUCH_MAP for kobo-tap.sh.
set -eu
here=$(dirname "$0")
. "$here/kobo-touch.sh"

seconds=${1:-10}
device=$(kobo_touch_device)
[ -n "$device" ] || { echo "No touchscreen found" >&2; exit 1; }
echo "Recording /dev/input/$device for $seconds seconds; tap the reader" >&2
# The recorder runs in the same ADB shell, which ends it before it decodes.
# struct input_event on the reader: time (two 4-byte fields), type, code
# (2 bytes each) and value (4 bytes). Busybox hexdump leaves out a format's
# trailing space after its last repetition, so each field leads with one.
remote=/tmp/kobo-touch-log.rec
kobo_adb shell "cat /dev/input/$device > $remote & recorder=\$!; sleep $seconds; kill \$recorder; \
hexdump -v -e '1/4 \"%u\" 1/4 \" %u\" 1/2 \" %u\" 1/2 \" %u\" 1/4 \" %d\" \"\\n\"' $remote; rm -f $remote" </dev/null \
    | tr -d '\r' | awk '
        $3 == 3 && $4 == 53 { x = $5 }
        $3 == 3 && $4 == 54 { y = $5 }
        $3 == 1 && $4 == 330 && $5 == 1 { pending = 1 }
        $3 == 0 && $4 == 0 && pending { print "touch x " x ", y " y; pending = 0 }
    '
