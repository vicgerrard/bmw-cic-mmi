#!/bin/ksh
# "Diagnostics" (DGPlugin) installer for the BMW CIC HIGH (encoded as /fs/usb0/copie_scr.sh).
#
#   HDD   /mnt/hbdebug/diag   ecu.txt, dtc/*.txt (units and fault texts); log.txt is the plugin's
#   flash Plugins/DGN         DGPlugin.so, DGPlugin.xml, DGPlugin.manifest (last: with it HmiMain loads the plugin)
#   alt   /mnt/hbuser/*/ro/Plugins/DGN (if that tree is there): DGPlugin.manifest
# The same stick again: nothing is installed, the logs go to DIAGLOG/<n>/ (the plugin's, the CIC's, CarPlay's).
# CarPlay (Plugins/CPL, /mnt/hbdebug/cpl) and Android Auto are never changed. Nothing is sent to the car.
# Reboots the CIC only if something on the flash changed. Its report: DIAGINSTALL.TXT.
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/bin:/mnt/EFS_RO/opt/bin:/mnt/EFS_RO/bin:/proc/boot
export PATH
umask 022
USB=/fs/usb0
PAY="$USB/DIAG"
LOG="$USB/DIAGINSTALL.TXT"
PLUG=/mnt/EFS_RO/Hmi/data/ro/Plugins
T="$PLUG/DGN"
D=/mnt/hbdebug/diag
V=/tmp/dg_dspload
[ -d "$PAY" ] || exit 0
VER=
[ -f "$PAY/VERSION" ] && read VER <"$PAY/VERSION"
echo "Diagnostics installer $VER" >"$LOG" || exit 80
exec >>"$LOG" 2>&1
date 2>/dev/null
flush() {
    /bin/sync 2>/dev/null
    sync 2>/dev/null
}
give_up() {
    echo "INSTALL_STOPPED $1"
    flush
    exit 81
}
cp "$PAY/dspload" "$V" && chmod 755 "$V" && "$V" verify "$V" "$PAY/dspload" || give_up NO_HELPER

# FREEKB: free KB on the file system holding $1 (the number before the "nn%" column of df); empty when not understood.
free_kb() {
    FREEKB=
    P=
    for W in $(df -k "$1" 2>/dev/null); do
        case "$W" in
        *%) case "$P" in '' | *[!0-9]*) ;; *) FREEKB=$P ;; esac ;;
        esac
        P=$W
    done
}
# inst SRC DST MODE: copy only if different, verify, rename. A failure leaves the old file.
inst() {
    "$V" verify "$2" "$1" >/dev/null 2>&1 && return 0
    if cp "$1" "$2.new" && "$V" verify "$2.new" "$1" >/dev/null && chmod "$3" "$2.new" && mv -f "$2.new" "$2" &&
        "$V" verify "$2" "$1" >/dev/null; then
        echo "INSTALLED $2"
        return 0
    fi
    rm -f "$2.new"
    echo "FAILED $2"
    return 1
}

# 1. Logs, when the plugin is installed already: DIAGLOG/<n>/, the first free of 1..30. The small and important ones
# first, CarPlay's big one last: a stick pulled out early still has the rest. LOGS_DONE is written when all are there.
#   diag.txt    the plugin's log (moved: one that could not be copied stays on the CIC)
#   slog.txt    the CIC's system log; core/ BMW's crash dumps and reset logs
#   cpl/        CarPlay's logs. Copied only: CarPlay has them open and, without a restart, would go on writing into a
#               deleted file.
one() { # one SRC DST: copy, count
    [ -f "$1" ] || return 0
    if cp "$1" "$2"; then
        N=$((N + 1))
        return 0
    fi
    echo "LOG_COPY_FAILED $1"
    BAD=$((BAD + 1))
    return 1
}
logs() {
    [ -d "$USB/DIAGLOG" ] || mkdir "$USB/DIAGLOG"
    L=
    for K in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30; do
        [ -d "$USB/DIAGLOG/$K" ] && continue
        L="$USB/DIAGLOG/$K"
        break
    done
    if [ -z "$L" ] || ! mkdir "$L"; then
        echo "LOGS_NO_DIR (DIAGLOG holds 30 folders; the logs stay on the CIC)"
        return 0
    fi
    echo "LOGS -> DIAGLOG/${L##*/}"
    N=0
    BAD=0
    if [ -f "$D/log.txt" ] && one "$D/log.txt" "$L/diag.txt"; then
        if "$V" verify "$L/diag.txt" "$D/log.txt" >/dev/null; then rm -f "$D/log.txt"; else echo LOG_DIAG_DIFFERS; fi
    fi
    sloginfo >"$L/slog.txt" 2>&1 || echo LOG_SLOG_FAILED
    flush
    if [ -d /mnt/hbdebug/core ] && mkdir "$L/core"; then
        ls -l /mnt/hbdebug/core >"$L/core/ls.txt" 2>&1
        for F in /mnt/hbdebug/core/*; do one "$F" "$L/core/${F##*/}"; done
    fi
    if [ -d /mnt/hbdebug/cpl/logs ] && mkdir "$L/cpl"; then
        ls -l /mnt/hbdebug/cpl/logs >"$L/cpl/ls.txt" 2>&1
        for F in /mnt/hbdebug/cpl/logs/*; do
            [ "${F##*/}" = cicplay.log ] || one "$F" "$L/cpl/${F##*/}"
        done
        flush
        one /mnt/hbdebug/cpl/logs/cicplay.log "$L/cpl/cicplay.log"
    fi
    flush
    echo "LOGS_DONE files $N, errors $BAD"
}
[ -f "$T/DGPlugin.manifest" ] && logs

# 2. The catalogue, to the hard disk. One mkdir per level: the CIC's mkdir -p fails across /mnt.
[ -d /mnt/hbdebug ] || give_up NO_HDD
free_kb /mnt/hbdebug
echo "HDD_FREE_KB $FREEKB"
[ -n "$FREEKB" ] && [ "$FREEKB" -lt 6000 ] && [ ! -f "$D/ecu.txt" ] && give_up HDD_FULL
[ -d "$D" ] || mkdir "$D" || give_up NO_HDD_DIR
[ -d "$D/dtc" ] || mkdir "$D/dtc" || give_up NO_HDD_DIR
inst "$PAY/ecu.txt" "$D/ecu.txt" 644 || give_up CATALOGUE
for F in "$PAY"/dtc/*.txt; do
    inst "$F" "$D/dtc/${F##*/}" 644 || give_up CATALOGUE
done
flush

# 3. The plugin, to the flash.
CHANGED=0
for S in so xml manifest; do "$V" verify "$T/DGPlugin.$S" "$PAY/DGPlugin.$S" >/dev/null 2>&1 || CHANGED=1; done
if [ "$CHANGED" = 1 ]; then
    free_kb "$PLUG"
    echo "FLASH_FREE_KB $FREEKB"
    [ -n "$FREEKB" ] && [ "$FREEKB" -lt 200 ] && give_up FLASH_FULL
    mount -uw /mnt/EFS_RO || mount -u -w /dev/fs0p3 /mnt/EFS_RO || give_up REMOUNT_NO_CHANGE
    OK=1
    [ -d "$T" ] || mkdir "$T" || OK=0
    rm -f "$T"/*.new
    for S in so xml manifest; do
        [ "$OK" = 1 ] || break
        inst "$PAY/DGPlugin.$S" "$T/DGPlugin.$S" 555 || OK=0
    done
    # Half a plugin is worse than none: without the manifest HmiMain loads nothing.
    [ "$OK" = 1 ] || rm -f "$T/DGPlugin.manifest"
    flush
    mount -ur /mnt/EFS_RO || mount -u -r /dev/fs0p3 /mnt/EFS_RO
    flush
    ls -l "$T"
    [ "$OK" = 1 ] || give_up PLUGIN_NOT_INSTALLED
    echo PLUGIN_INSTALLED
else
    echo PLUGIN_SAME
fi
for ALT in /mnt/hbuser/*/ro/Plugins; do
    [ -d "$ALT" ] || continue
    [ -d "$ALT/DGN" ] || mkdir "$ALT/DGN" || {
        echo "ALT_DIR_FAILED $ALT"
        continue
    }
    inst "$PAY/DGPlugin.manifest" "$ALT/DGN/DGPlugin.manifest" 644
done
echo DONE
flush
if [ "$CHANGED" = 1 ]; then
    echo REBOOTING
    flush
    "$V" sysreboot
    echo "REBOOT_FAILED rc=$? (switch the CIC off and on)"
fi
rm -f "$V"
flush
