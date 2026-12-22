#!/bin/sh
set -eu
umask 077
base=/usr/local/Kobo/wired-adb
run=/tmp/kobo-wired-adb
g=/sys/kernel/config/usb_gadget/kobo_wired_adb
ep=/dev/usb-ffs/adb
stock=/usr/local/Kobo/udev/usb
markers=/mnt/onboard/.adds/nickel-adb
stop_session() {
    [ -d "$run" ] || return 0
    [ -s "$run/pid" ] || return 1
    read -r pid < "$run/pid"
    case "$pid" in ''|*[!0-9]*) return 1;; esac
    # The plugin passes Nickel's model name after "session".
    case "$(tr '\000' ' ' < "/proc/$pid/cmdline")" in
        "/bin/sh $base/wired-adb.sh session "*) ;;
        *) return 1 ;;
    esac
    kill -TERM "$pid" || return 1
    i=0
    while [ -d "$run" ]; do
        [ "$i" -lt 10 ] || return 1
        sleep 1
        i=$((i+1))
    done
}

case "${1:-}" in
enable)
    [ -f /mnt/onboard/.kobo/version ] && [ -f "$markers/uninstall" ] || exit 1
    [ ! -d "$run" ] || { [ -f "$run/ready" ] && [ -f "$markers/enabled" ]; exit; }
    /usr/bin/setsid /bin/sh "$base/wired-adb.sh" session "${2-}" enable </dev/null >/dev/null 2>&1 &
    starter=$!
    while kill -0 "$starter" 2>/dev/null; do
        [ ! -f "$run/ready" ] || exit 0
        sleep 1
    done
    [ -f "$run/ready" ] && [ -f "$markers/enabled" ]
    exit ;;
disable)
    [ -f /mnt/onboard/.kobo/version ] || exit 1
    if mkdir "$run" 2>/dev/null; then
        trap 'rmdir "$run"' EXIT
        rm -f "$markers/enabled"
        exit
    fi
    # Only a ready session has finished choosing its storage handoff.
    [ -f "$run/ready" ] || exit 1
    if [ -f "$run/composite" ]; then
        exec 9>"$run/usb.lock"
        flock -x 9
        link=$g/configs/c.1/mass_storage.0
        if [ -f "$run/borrowed" ]; then link=${g%/*}/g1/configs/c.1/mass_storage.wiredadb; fi
        [ -f /mnt/onboard/.kobo/version ] && [ ! -e "$link" ] || exit 1
    fi
    rm -f "$markers/enabled"
    if [ -f "$run/composite" ]; then
        touch "$run/composite-stopping"
        exec 9>&-
    fi
    stop_session
    exit ;;
start) [ -f "$markers/enabled" ] || exit 0; exec /usr/bin/setsid /bin/sh "$base/wired-adb.sh" session "${2-}" ;;
stop) stop_session; exit ;;
uninstall)
    stop_session
    [ -f /mnt/onboard/.kobo/version ] || exit 1
    [ ! -d "$g" ] && [ ! "$stock" -ef "$base/storage-handoff.sh" ] || exit 1
    mkdir "$run" || exit 1
    trap 'rmdir "$run"' EXIT
    rm -f "$markers/enabled" "$base/LICENSE-adbd" "$base/usb-only" "$base/adbd" "$base/storage-handoff.sh"
    for lib in libbsd.so.0 libcrypto.so.3 libmd.so.0 libc.so.6 ld-linux-armhf.so.3; do
        rm -f "$base/lib/$lib"
    done
    rm -f "$base/wired-adb.sh"
    [ ! -d "$base/lib" ] || rmdir "$base/lib"
    rmdir "$base"
    rmdir "$markers" 2>/dev/null || :
    exit ;;
session) ;;
*) exit 2 ;;
esac
# Nickel's name for this model, such as "Kobo Clara BW". The ADB banner uses ";" and "=".
model=${2-}
request=${3-}
case "$model" in
    ''|*[';=']*) model=Kobo ;;
esac

mkdir "$run"
exec </dev/null >/tmp/kobo-wired-adb.log 2>&1
owned=no
borrowed=no
helper_mounted=no
configfs_mounted=no
mounted=no
endpoint_dir=no
pts_dir=no
pts_mounted=no
child=
cleanup() {
    trap - EXIT HUP INT TERM
    set +e
    exec 9>&-
    rm -f "$run/ready" "$run/controller-state" "$run/cable-state"
    if [ -f "$run/composite" ]; then
        # Keep the helper in place until a pending export is safely detached.
        if ! /bin/sh "$base/storage-handoff.sh" cleanup-composite; then
            echo "Unable to release composite storage"
            return
        fi
    elif { [ "$owned" = yes ] || [ "$borrowed" = yes ]; } && [ -n "$(cat "$g/UDC")" ]; then
        echo '' > "$g/UDC"
    fi
    if [ -n "$child" ]; then kill "$child" 2>/dev/null; wait "$child" 2>/dev/null; fi
    if [ "$pts_mounted" = yes ]; then umount -l /dev/pts; fi
    if [ "$pts_dir" = yes ]; then rmdir /dev/pts; fi
    if [ "$mounted" = yes ]; then umount "$ep"; fi
    if [ "$endpoint_dir" = yes ]; then rmdir "$ep"; fi
    if [ "$owned" = yes ] || [ "$borrowed" = yes ]; then
        rm -f "$g/configs/c.1/ffs.wiredadb"
        [ ! -d "$g/functions/ffs.wiredadb" ] || rmdir "$g/functions/ffs.wiredadb"
    fi
    if [ "$owned" = yes ]; then
        for d in configs/c.1 strings/0x409; do
            [ ! -d "$g/$d" ] || rmdir "$g/$d"
        done
        rmdir "$g"
    elif [ "$borrowed" = yes ]; then
        [ -z "$(cat "$g/UDC")" ] && [ ! -e "$g/functions/ffs.wiredadb" ] || return 1
        cat "$run/stock-product-id" > "$g/idProduct" &&
            cat "$run/stock-product" > "$g/strings/0x409/product" &&
            { [ -L "$storage_link" ] || ln -s "$storage_function" "$storage_link"; } || return 1
        rm -f "$run/borrowed"
    fi
    if [ "$helper_mounted" = yes ] && { [ "$owned" = no ] || [ ! -d "$g" ]; }; then
        umount -l "$stock"
    fi
    if [ "$configfs_mounted" = yes ]; then
        set -- "${g%/*}"/*
        # Another USB gadget may have appeared after this session started.
        if [ "$#" -eq 1 ] && [ ! -e "$1" ]; then umount /sys/kernel/config; fi
    fi
    rm -f "$run/stock-product-id" "$run/stock-product" "$run/pid" "$run/composite" "$run/composite-pending" "$run/composite-stopping" "$run/usb.lock"
    rmdir "$run"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
echo "$$" > "$run/pid"
version=$(cut -d, -f3 /mnt/onboard/.kobo/version)
case "$version" in 4.*) ;; *) echo "Unsupported firmware"; exit 1;; esac
# A single controller is unambiguous. Probe the actual gadget function and
# endpoints below before changing the stock USB helper or binding the UDC.
set -- /sys/class/udc/*
[ "$#" -eq 1 ] && [ -d "$1" ] || { echo "Unsupported USB controller"; exit 1; }
udc=${1##*/}
[ -f "$stock" ] && [ ! "$stock" -ef "$base/storage-handoff.sh" ] || exit 1
if [ ! -d "${g%/*}" ]; then
    if [ ! -d /sys/kernel/config ] || grep -q ' /sys/kernel/config ' /proc/mounts; then
        echo "USB gadget configfs unavailable"
        exit 1
    fi
    if ! mount -t configfs none /sys/kernel/config; then
        echo "Cannot mount USB gadget configfs"
        exit 1
    fi
    configfs_mounted=yes
    [ -d "${g%/*}" ] || { echo "USB gadget configfs unavailable"; exit 1; }
fi
for other in "${g%/*}"/*/UDC; do
    [ ! -f "$other" ] || [ -z "$(cat "$other")" ] || { echo "USB already in use"; exit 1; }
done
# Some kernels register a single android0 even for an unbound gadget.
# Reuse Kobo's idle, storage-only configuration after a stock export.
stock_gadget=${g%/*}/g1
if [ -d "$stock_gadget" ]; then
    mount -o bind "$base/storage-handoff.sh" "$stock"
    helper_mounted=yes
    g=$stock_gadget
    storage_function=$g/functions/mass_storage.0
    storage_link=$g/configs/c.1/mass_storage.0
    set -- "$g"/configs/*
    [ "$#" = 1 ] && [ "$1" = "$g/configs/c.1" ] || exit 1
    set -- "$g"/functions/*
    [ "$#" = 1 ] && [ "$1" = "$storage_function" ] || exit 1
    for entry in "$g/configs/c.1"/*; do
        [ ! -L "$entry" ] || [ "$entry" = "$storage_link" ] || exit 1
    done
    [ -L "$storage_link" ] && [ "$storage_link" -ef "$storage_function" ] &&
        [ "$(cat "$g/idVendor")" = 0x2237 ] &&
        [ "$(cat "$g/strings/0x409/manufacturer")" = Kobo ] &&
        [ "$(cat "$g/configs/c.1/strings/0x409/configuration")" = KOBOeReader ] &&
        [ -f /mnt/onboard/.kobo/version ] && [ -z "$(cat "$g/UDC")" ] || exit 1
    cat "$g/idProduct" > "$run/stock-product-id"
    cat "$g/strings/0x409/product" > "$run/stock-product"
    borrowed=yes
    touch "$run/borrowed"
    rm "$storage_link"
else
    mkdir "$g"
    owned=yes
    echo 0x2237 > "$g/idVendor"
    mkdir "$g/strings/0x409" "$g/configs/c.1"
fi
# USB identity of the debugging gadget. The firmware sets its own storage ID.
echo 0x4237 > "$g/idProduct"
serial=$(cut -d, -f1 /mnt/onboard/.kobo/version)
[ -n "$serial" ]
if [ "$owned" = yes ]; then
    echo "$serial" > "$g/strings/0x409/serialnumber"
    echo Kobo > "$g/strings/0x409/manufacturer"
fi
echo "NickelADB" > "$g/strings/0x409/product"
mkdir "$g/functions/ffs.wiredadb"
ln -s "$g/functions/ffs.wiredadb" "$g/configs/c.1/ffs.wiredadb"
mkdir -p /dev/usb-ffs
mkdir "$ep"
endpoint_dir=yes
mount -t functionfs wiredadb "$ep"
mounted=yes
[ -e "$ep/ep0" ]
# Nickel can boot without devpts. ADB's interactive shell needs a PTY slave.
if ! grep -q ' /dev/pts devpts ' /proc/mounts; then
    if [ ! -d /dev/pts ]; then mkdir /dev/pts; pts_dir=yes; fi
    mount -t devpts -o mode=620 devpts /dev/pts
    pts_mounted=yes
fi
device=${PRODUCT:-kobo}
case "$device" in
    *[!a-zA-Z0-9_-]*) device=kobo ;;
esac
[ "${#device}" -le 64 ] || device=kobo
"$base/adbd" kobo "$model" "$device" &
child=$!
i=0
until [ -e "$ep/ep1" ] && [ -e "$ep/ep2" ]; do
    kill -0 "$child" && [ "$i" -lt 10 ] || { echo "ADB endpoint setup failed"; exit 1; }
    sleep 1
    i=$((i+1))
done
[ -f "$markers/uninstall" ] || exit 1
[ "$request" = enable ] || [ -f "$markers/enabled" ] || exit 1
/bin/sh "$base/storage-handoff.sh" prepare-composite "$udc" || :
if [ -f "$run/composite-pending" ]; then
    exec 9>"$run/usb.lock"
    flock -x 9
fi
if [ "$helper_mounted" = no ]; then
    mount -o bind "$base/storage-handoff.sh" "$stock"
    helper_mounted=yes
fi
[ "$stock" -ef "$base/storage-handoff.sh" ] || exit 1
echo "$udc" > "$g/UDC"
[ "$request" != enable ] || touch "$markers/enabled"
if [ -f "$run/composite-pending" ]; then
    mv "$run/composite-pending" "$run/composite"
fi
# Keep the standby hook independent of the optional toolbar. Link to the
# live attributes, not a snapshot of the cable state at startup.
if [ -r "/sys/class/udc/$udc/state" ]; then
    ln -s "/sys/class/udc/$udc/state" "$run/controller-state" || :
    for port in /sys/class/extcon/*/cable.*; do
        [ -r "$port/name" ] && [ -r "$port/state" ] || continue
        [ "$(cat "$port/name")" = USB ] || continue
        ln -s "$port/state" "$run/cable-state" || :
        break
    done
    if [ ! -L "$run/cable-state" ]; then
        for supply in /sys/class/power_supply/*; do
            [ -r "$supply/type" ] && [ -r "$supply/online" ] || continue
            [ "$(cat "$supply/type")" = USB ] || continue
            ln -s "$supply/online" "$run/cable-state" || :
            break
        done
    fi
fi
touch "$run/ready"
exec 9>&-
wait "$child"
