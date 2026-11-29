#!/bin/sh
# Firmware 4's stock helper owns a separate gadget. Where the kernel and
# storage layout allow it, NickelADB uses one gadget for both USB functions.
set -eu
umask 077
base=/usr/local/Kobo/wired-adb
stock=/usr/local/Kobo/udev/usb
g=/sys/kernel/config/usb_gadget/kobo_wired_adb
run=/tmp/kobo-wired-adb
onboard=/mnt/onboard
mass_storage=$g/functions/mass_storage.0
if [ -f "$run/borrowed" ]; then
    g=${g%/*}/g1
    mass_storage=$g/functions/mass_storage.wiredadb
fi
link=$g/configs/c.1/${mass_storage##*/}
lun=$mass_storage/lun.0

mounted() {
    grep -q ' /mnt/onboard ' /proc/mounts
}

block_mounted() {
    # The device number catches aliases and bind mounts of the same partition.
    awk -v device="$device_number" '$3 == device { found = 1 } END { exit !found }' /proc/self/mountinfo
}

layout_supported() {
    if grep -q ' /mnt/sd ' /proc/mounts; then return 1; fi
    awk -v device="$device_number" '
        $3 == device { count++; if ($5 != "/mnt/onboard") other = 1 }
        END { exit (count != 1 || other) }
    ' /proc/self/mountinfo || return 1
    case "${PLATFORM:-}" in
        mt811*) return 0 ;; # Stock MediaTek only exports onboard storage.
    esac
    # The legacy helper exports all non-EFI FAT volumes. Let it keep handling
    # the connection when it has another volume to export.
    volumes=$(blkid) || return 1
    printf '%s\n' "$volumes" | awk -v onboard="$partition:" '
        /TYPE="vfat"/ && !/EFI/ {
            if ($1 != onboard) other = 1
            else found = 1
        }
        END { exit (!found || other) }
    '
}

prepare_composite() {
    controller=$1
    command -v flock >/dev/null && command -v dosfsck >/dev/null &&
        [ -x /usr/local/Kobo/udev/plug ] || return 1
    partition=$(awk '$2 == "/mnt/onboard" && $3 == "vfat" { print $1 }' /proc/mounts)
    printf '%s\n' "$partition" | grep -q '^/dev/mmcblk[0-9][0-9]*p[0-9][0-9]*$' &&
        [ -b "$partition" ] || return 1
    device_number=$(cat "/sys/class/block/${partition##*/}/dev") || return 1
    printf '%s\n' "$device_number" | grep -q '^[0-9][0-9]*:[0-9][0-9]*$' &&
        block_mounted && layout_supported || return 1

    # Probe the actual configfs function without linking it or giving it a disk.
    mkdir "$mass_storage" || return 1
    supported=no
    if [ -w "$lun/file" ] && echo 1 > "$lun/removable" &&
        [ "$(cat "$lun/removable")" = 1 ]; then
        supported=yes
    fi
    rmdir "$mass_storage" && [ "$supported" = yes ] || return 1
    printf '%s %s %s\n' "$controller" "$partition" "$device_number" > "$run/composite-pending"
}

load_composite() {
    read -r controller partition device_number < "$run/composite"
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
    if block_mounted; then return 1; fi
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
    ticket=$(mktemp "$run/storage-export.XXXXXX") || return 1
    # A lazy unmount could leave Nickel or an ADB shell writing through an
    # open file. Only a complete unmount permits export.
    if ! umount "$onboard"; then
        rm -f "$ticket"
        return 1
    fi
    if ! mounted && ! block_mounted && offline &&
        mkdir "$mass_storage" && echo 1 > "$lun/removable" &&
        ! mounted && ! block_mounted &&
        echo "$partition" > "$lun/file" &&
        [ "$(cat "$lun/file")" = "$partition" ] &&
        ln -s "$mass_storage" "$link" && online; then
        # Exec a fresh shell so the parent shell's saved lock descriptor
        # cannot survive in the background process.
        /bin/sh "$base/storage-handoff.sh" watch-eject "$ticket" </dev/null >/dev/null 2>&1 9>&- &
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
    prepare-composite) prepare_composite "$2"; exit ;;
    watch-eject)
        case "${2:-}" in "$run"/storage-export.??????) watch_eject "$2"; exit ;; esac
        exit 1 ;;
    cleanup-composite)
        [ -f "$run/composite" ] || exit 1
        exec 9>"$run/usb.lock"
        flock -x 9
        load_composite
        touch "$run/composite-stopping"
        detach_storage && restore_onboard
        exit ;;
esac

if [ -f "$run/composite-pending" ] || [ -f "$run/composite" ]; then
    exec 9>"$run/usb.lock"
    flock -x 9
    # The session publishes the layout only after it owns the USB controller.
    [ -f "$run/composite" ] || exit 1
    load_composite
    if [ -f "$run/composite-stopping" ]; then
        [ "${ACTION:-}" = remove ] && detach_storage && restore_onboard
        exit
    fi
    case "${ACTION:-}" in
        add)
            if [ -L "$link" ] || layout_supported; then
                add_storage
                exit
            fi
            # The layout may change after startup, for example when an SD
            # card is inserted. Let stock handle the new set of volumes.
            exec 9>&- ;;
        remove) remove_storage; exit ;;
        *) exit 0 ;;
    esac
fi

# The stock helper can be covered before an idle gadget is reconfigured.
[ -f "$run/ready" ] || exit 1

# Other devices still use the firmware's unmodified storage helper.
/bin/sh "$base/wired-adb.sh" stop
[ ! -d "$run" ] && [ ! "$stock" -ef "$base/storage-handoff.sh" ] || exit 1
exec /bin/sh "$stock" "$@"
