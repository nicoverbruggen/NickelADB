#!/bin/sh
# Firmware 4's stock helper owns a separate gadget. On the supported Clara BW
# firmware, NickelADB's gadget owns both functions and handles the storage LUN.
set -eu
umask 077
base=/usr/local/Kobo/wired-adb
stock=/usr/local/Kobo/udev/usb
g=/sys/kernel/config/usb_gadget/kobo_wired_adb
run=/tmp/kobo-wired-adb
onboard=/mnt/onboard
partition=/dev/mmcblk0p12
controller=11211000.usb
mass_storage=$g/functions/mass_storage.0
link=$g/configs/c.1/mass_storage.0
lun=$mass_storage/lun.0

mounted() {
    grep -q ' /mnt/onboard ' /proc/mounts
}

offline() {
    if [ -n "$(cat "$g/UDC")" ]; then
        echo '' > "$g/UDC" || return 1
    fi
    [ -z "$(cat "$g/UDC")" ]
}

online() {
    echo "$controller" > "$g/UDC"
}

detach_storage() {
    offline || return 1
    rm -f "$run"/storage-export.*
    if [ -L "$link" ]; then
        rm "$link" || return 1
    fi
    if [ -d "$mass_storage" ]; then
        echo '' > "$lun/file" && [ -z "$(cat "$lun/file")" ] &&
            rmdir "$mass_storage" || return 1
    fi
}

restore_onboard() {
    if mounted; then
        grep -q "^$partition $onboard vfat " /proc/mounts
        return
    fi
    # Keep the stock repair and mount options, and leave an unrepaired volume
    # detached so neither the host nor the reader can write to it.
    dosfsck -a -w "$partition" || dosfsck -a -w "$partition" ||
        dosfsck -a -w "$partition" || dosfsck -a -w "$partition" || return 1
    mount -o noatime,nodiratime,shortname=mixed,utf8 -t vfat "$partition" "$onboard" &&
        grep -q "^$partition $onboard vfat " /proc/mounts
}

watch_eject() {
    ticket=$1
    while [ -f "$ticket" ]; do
        sleep 1
        [ -f "$ticket" ] || return 0
        # A composite device can remain connected after the host ejects only
        # its disk. The removable LUN drops its backing file after SCSI eject.
        # Deliver Nickel's normal removal event after that release.
        if (
            exec 9>"$run/usb.lock"
            flock -x 9 &&
                [ -f "$ticket" ] && [ -L "$link" ] &&
                backing=$(cat "$lun/file") && [ -z "$backing" ] &&
                ACTION=offline STARTUP=0 /bin/sh /usr/local/Kobo/udev/plug 9>&-
        ); then
            return
        fi
    done
}

add_storage() {
    if [ -L "$link" ] && [ "$(cat "$lun/file")" = "$partition" ] && ! mounted; then
        [ "$(cat "$g/UDC")" = "$controller" ]
        return
    fi

    [ ! -e "$mass_storage" ] && [ ! -e "$link" ] &&
        grep -q "^$partition $onboard vfat " /proc/mounts || return 1
    sync
    # A lazy unmount could leave Nickel or an ADB shell writing through an
    # open file. Only a complete unmount permits export.
    umount "$onboard" || return 1
    if ! mounted && offline &&
        mkdir "$mass_storage" && echo 1 > "$lun/removable" &&
        ! mounted &&
        echo "$partition" > "$lun/file" &&
        [ "$(cat "$lun/file")" = "$partition" ] &&
        ln -s "$mass_storage" "$link" && online; then
        if ticket=$(mktemp "$run/storage-export.XXXXXX"); then
            # Exec a fresh shell so the parent shell's saved lock descriptor
            # cannot survive in the background process.
            /bin/sh "$base/storage-handoff.sh" watch-eject "$ticket" </dev/null >/dev/null 2>&1 9>&- &
        fi
        return 0
    fi

    # Undo a partial export before giving the disk back to Nickel.
    if detach_storage && restore_onboard; then online || :; fi
    return 1
}

remove_storage() {
    if [ ! -e "$mass_storage" ] && [ ! -e "$link" ] && mounted; then
        return 0
    fi
    detach_storage && restore_onboard && online
}

case "${1:-}" in
    watch-eject)
        case "${2:-}" in "$run"/storage-export.??????) watch_eject "$2"; exit ;; esac
        exit 1 ;;
    cleanup-composite)
        [ -f "$run/composite" ] || exit 1
        exec 9>"$run/usb.lock"
        flock -x 9
        touch "$run/composite-stopping"
        detach_storage && restore_onboard
        exit ;;
esac

if [ -f "$run/composite" ]; then
    exec 9>"$run/usb.lock"
    flock -x 9
    [ -f "$run/composite" ] || exit 1
    if [ -f "$run/composite-stopping" ]; then
        [ "${ACTION:-}" = remove ] && detach_storage && restore_onboard
        exit
    fi
    case "${ACTION:-}" in
        add) add_storage; exit ;;
        remove) remove_storage; exit ;;
        *) exit 0 ;;
    esac
fi

# Other devices still use the firmware's unmodified storage helper.
/bin/sh "$base/wired-adb.sh" stop
[ ! -d "$g" ] && [ ! "$stock" -ef "$base/storage-handoff.sh" ] || exit 1
exec /bin/sh "$stock" "$@"
