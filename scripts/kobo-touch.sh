# Shared helpers for the scripts in this folder. Source it; do not run it.
#
# ADB selects the adb binary (default: adb). Set ANDROID_SERIAL to choose a
# reader when more than one is connected. KOBO_TOUCH_DEVICE overrides the
# touchscreen's event device, for example event1.

kobo_adb() {
    "${ADB:-adb}" "$@"
}

# Prints the event device of the touchscreen: the input device that reports
# ABS_MT_POSITION_X (code 53).
kobo_touch_device() {
    if [ -n "${KOBO_TOUCH_DEVICE:-}" ]; then
        printf '%s\n' "$KOBO_TOUCH_DEVICE"
        return
    fi
    kobo_adb shell cat /proc/bus/input/devices </dev/null | tr -d '\r' | awk '
        /^H: Handlers=/ { handler = ""; for (i = 2; i <= NF; i++) if ($i ~ /^(Handlers=)?event[0-9]+$/) { handler = $i; sub(/^Handlers=/, "", handler) } }
        /^B: ABS=/ { sub(/^B: ABS=/, ""); print handler " " $0 }
    ' | while read -r handler words; do
        last=${words##* }
        if [ ${#last} -gt 8 ]; then
            # 64-bit words: bit 53 is in the last one.
            bit=$(( (0x$last >> 53) & 1 ))
        else
            rest=${words% *}
            [ "$rest" = "$words" ] && continue
            previous=${rest##* }
            bit=$(( (0x$previous >> 21) & 1 ))
        fi
        if [ "$bit" = 1 ]; then
            printf '%s\n' "$handler"
            break
        fi
    done
}

# Prints VALUE as BYTES little-endian bytes, in printf octal escapes.
kobo_le() {
    value=$1
    count=$2
    while [ "$count" -gt 0 ]; do
        printf '\\%03o' $(( value & 255 ))
        value=$(( value >> 8 ))
        count=$(( count - 1 ))
    done
}

# Prints one 32-bit struct input_event (16 bytes) with a zero time stamp.
kobo_event() {
    kobo_le 0 8
    kobo_le "$1" 2
    kobo_le "$2" 2
    kobo_le "$3" 4
}
