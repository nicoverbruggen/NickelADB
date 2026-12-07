#!/bin/sh
# Checks the helpers in scripts/ against a fake adb, without a reader.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Input devices of a Clara BW with firmware 4.46.
cat >"$tmp/devices" <<'EOF'
I: Bus=0019 Vendor=0001 Product=0001 Version=0100
N: Name="gpio-keys"
H: Handlers=event0 perfmgr
B: EV=100013
B: KEY=8 0

I: Bus=0000 Vendor=0000 Product=0000 Version=0000
N: Name="cyttsp5_mt"
H: Handlers=event1 perfmgr
B: EV=f
B: ABS=ef30000 1000003

I: Bus=0019 Vendor=0001 Product=0001 Version=0100
N: Name="bd71828-pwrkey"
H: Handlers=event2 perfmgr
B: EV=13
EOF

# The fake adb answers from fixtures. A shell command that writes events
# writes them to $tmp/input-eventN instead.
cat >"$tmp/adb" <<EOF
#!/bin/sh
tmp=$tmp
EOF
cat >>"$tmp/adb" <<'EOF'
command=$1
shift
case $command in
    pull)
        cp "$tmp/framebuffer" "$2"
        ;;
    shell)
        case $* in
            "cat /proc/bus/input/devices") cat "$tmp/devices" ;;
            "cat /sys/class/graphics/fb0/modes") printf '%s\r\n' "$FAKE_MODES" ;;
            "cat /sys/class/graphics/fb0/bits_per_pixel") printf '32\r\n' ;;
            "cat /sys/class/graphics/fb0/stride") printf '%s\r\n' "$FAKE_STRIDE" ;;
            "cat /sys/class/graphics/fb0/pan") printf '0,0\r\n' ;;
            *printf*)
                printf '%s\n' "$*" | sed -e "s#> /dev/input/#>> $tmp/input-#g" -e 's/usleep [0-9]*;//' >"$tmp/command"
                sh "$tmp/command"
                ;;
        esac
        ;;
esac
EOF
chmod +x "$tmp/adb"
export ADB="$tmp/adb"

fail() {
    echo "FAIL: $1" >&2
    exit 1
}

hex() {
    od -An -v -tx1 "$1" | tr -s ' \n' ' ' | sed 's/^ //; s/ $//'
}

# A tap at screen (108, 149) on a 1072-pixel-wide screen is touch (149, 964).
FAKE_MODES=U:1072x1448p-0 FAKE_STRIDE=4288 sh "$root/scripts/kobo-tap.sh" 108 149
[ -f "$tmp/input-event1" ] || fail "the tap did not go to the touchscreen, event1"
size=$(wc -c <"$tmp/input-event1" | tr -d ' ')
[ "$size" -eq $(( (15 + 6) * 16 )) ] || fail "the tap wrote $size bytes"
# Events 1, 5 and 6 of the press: BTN_TOOL_FINGER down, ABS_MT_POSITION_X
# 149 and ABS_MT_POSITION_Y 964.
event() {
    dd if="$tmp/input-event1" bs=16 skip="$1" count=1 2>/dev/null >"$tmp/event"
    hex "$tmp/event"
}
[ "$(event 0)" = "00 00 00 00 00 00 00 00 01 00 45 01 01 00 00 00" ] || fail "tool finger: $(event 0)"
[ "$(event 4)" = "00 00 00 00 00 00 00 00 03 00 35 00 95 00 00 00" ] || fail "touch x: $(event 4)"
[ "$(event 5)" = "00 00 00 00 00 00 00 00 03 00 36 00 c4 03 00 00" ] || fail "touch y: $(event 5)"
[ "$(event 20)" = "00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00" ] || fail "last event: $(event 20)"

# KOBO_TOUCH_MAP=none passes screen pixels through.
rm "$tmp/input-event1"
KOBO_TOUCH_MAP=none FAKE_MODES=U:1072x1448p-0 FAKE_STRIDE=4288 sh "$root/scripts/kobo-tap.sh" 108 149
[ "$(event 4)" = "00 00 00 00 00 00 00 00 03 00 35 00 6c 00 00 00" ] || fail "unmapped touch x: $(event 4)"

# The power button is the pwrkey device.
sh "$root/scripts/kobo-power.sh"
[ "$(hex "$tmp/input-event2")" = "00 00 00 00 00 00 00 00 01 00 74 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 01 00 74 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00" ] \
    || fail "power button: $(hex "$tmp/input-event2")"

# A 4 by 2 framebuffer becomes a top-down 32-bit BMP with the same bytes.
printf '\001\002\003\004\005\006\007\010\011\012\013\014\015\016\017\020\021\022\023\024\025\026\027\030\031\032\033\034\035\036\037\040' >"$tmp/framebuffer"
FAKE_MODES=U:4x2p-0 FAKE_STRIDE=16 sh "$root/scripts/kobo-screenshot.sh" "$tmp/screen.bmp" >/dev/null
header=$(dd if="$tmp/screen.bmp" bs=54 count=1 2>/dev/null | od -An -v -tx1 | tr -s ' \n' ' ' | sed 's/^ //; s/ $//')
[ "$header" = "42 4d 56 00 00 00 00 00 00 00 36 00 00 00 28 00 00 00 04 00 00 00 fe ff ff ff 01 00 20 00 00 00 00 00 20 00 00 00 13 0b 00 00 13 0b 00 00 00 00 00 00 00 00 00 00" ] \
    || fail "BMP header: $header"
dd if="$tmp/screen.bmp" bs=54 skip=1 2>/dev/null | cmp -s - "$tmp/framebuffer" || fail "BMP pixels differ from the framebuffer"

echo "PASS: scripts"
