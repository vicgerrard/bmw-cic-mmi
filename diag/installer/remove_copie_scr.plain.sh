#!/bin/ksh
# Removes "Diagnostics" (DGPlugin) from the BMW CIC HIGH (encoded as /fs/usb0/copie_scr.sh): flash Plugins/DGN, its
# copy under /mnt/hbuser, /mnt/hbdebug/diag. The plugin's log goes to the stick first (DIAGLOG-LAST.TXT). CarPlay and
# Android Auto are never touched. Reboots once if the plugin was there. Its report: DIAGREMOVE.TXT.
PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/bin:/mnt/EFS_RO/opt/bin:/mnt/EFS_RO/bin:/proc/boot
export PATH
USB=/fs/usb0
T=/mnt/EFS_RO/Hmi/data/ro/Plugins/DGN
D=/mnt/hbdebug/diag
V=/tmp/dg_dspload
echo "Diagnostics removal" >"$USB/DIAGREMOVE.TXT" || exit 80
exec >>"$USB/DIAGREMOVE.TXT" 2>&1
flush() {
    /bin/sync 2>/dev/null
    sync 2>/dev/null
}
GONE=0
[ -f "$D/log.txt" ] && cp "$D/log.txt" "$USB/DIAGLOG-LAST.TXT" && echo LOG_COPIED
if [ -d "$T" ]; then
    if mount -uw /mnt/EFS_RO || mount -u -w /dev/fs0p3 /mnt/EFS_RO; then
        rm -f "$T/DGPlugin.manifest" "$T/DGPlugin.so" "$T/DGPlugin.xml" "$T"/*.new
        rm -r "$T" && echo FLASH_REMOVED || echo FLASH_REMOVE_FAILED
        GONE=1
        flush
        mount -ur /mnt/EFS_RO || mount -u -r /dev/fs0p3 /mnt/EFS_RO
    else
        echo REMOUNT_FAILED_NO_CHANGE
    fi
fi
for ALT in /mnt/hbuser/*/ro/Plugins; do
    [ -d "$ALT/DGN" ] && rm -f "$ALT/DGN/DGPlugin.manifest" && rm -r "$ALT/DGN" && echo "ALT_REMOVED $ALT"
done
if [ -d "$D" ]; then
    rm -f "$D"/dtc/*.txt "$D"/dtc/*.new "$D/ecu.txt" "$D/ecu.txt.new" "$D/log.txt"
    rm -r "$D/dtc"
    rm -r "$D" && echo HDD_REMOVED || echo HDD_REMOVE_FAILED
fi
echo "DONE (plugin was installed: $GONE)"
flush
if [ "$GONE" = 1 ]; then
    for H in "$USB/DIAG/dspload" /mnt/hbdebug/cpl/dspload; do
        [ -f "$H" ] || continue
        cp "$H" "$V" && chmod 755 "$V" && "$V" verify "$V" "$H" && "$V" sysreboot
        break
    done
    echo "NO_REBOOT (switch the CIC off and on)"
    flush
fi
