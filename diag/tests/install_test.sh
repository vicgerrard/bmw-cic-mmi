#!/bin/sh
# Установщик и удаление в контейнере: диски CIC - папки, mount и dspload - заглушки, флеш - маленький tmpfs.
F=0; ok() { if eval "$2"; then :; else F=$((F+1)); echo "  ОШИБКА: $1"; sed 's/^/      /' /fs/usb0/DIAGINSTALL.TXT | tail -8; fi; }
P=/mnt/EFS_RO/Hmi/data/ro/Plugins; mkdir -p /fs/usb0 $P/CPL /mnt/hbdebug/cpl /mnt/hbuser/x/ro/Plugins; echo cpl >$P/CPL/CPPlugin.so; echo lib >/mnt/hbdebug/cpl/libcicplay.so
cat >/tmp/dspload <<'D'
#!/bin/sh
case $1 in verify) cmp -s "$2" "$3";; sysreboot) echo R >>/tmp/reboots;; esac
D
printf '#!/bin/sh\n[ -f /tmp/noremount ] && exit 1\necho "$*" >>/tmp/mounts\n' >/bin/mount.t; chmod 755 /bin/mount.t; cp /bin/mount.t /usr/bin/mount; rm -f /bin/mount; cp /bin/mount.t /bin/mount
cp -r /tmp/usb/* /fs/usb0/; cp /tmp/dspload /fs/usb0/DIAG/dspload; cp /tmp/dspload /mnt/hbdebug/cpl/dspload
printf '#!/bin/sh\necho syslog\n' >/usr/bin/sloginfo; chmod 755 /usr/bin/sloginfo; mkdir -p /mnt/hbdebug/cpl/logs /mnt/hbdebug/core; echo big >/mnt/hbdebug/cpl/logs/cicplay.log; echo pl >/mnt/hbdebug/cpl/logs/plugin.log; echo c1 >/mnt/hbdebug/core/a.core
sum0=$(cat $P/CPL/* /mnt/hbdebug/cpl/dspload /mnt/hbdebug/cpl/lib* /mnt/hbdebug/cpl/logs/* | md5sum); run() { sh /tmp/inst.sh; }; rb() { [ -f /tmp/reboots ] && wc -l </tmp/reboots || echo 0; }
run; ok "первая установка" '[ $(rb) = 1 ] && cmp -s $P/DGN/DGPlugin.so /fs/usb0/DIAG/DGPlugin.so && [ -f $P/DGN/DGPlugin.manifest ] && [ $(ls /mnt/hbdebug/diag/dtc | wc -l) = $(ls /fs/usb0/DIAG/dtc | wc -l) ] && [ -f /mnt/hbuser/x/ro/Plugins/DGN/DGPlugin.manifest ] && grep -q "^DONE" /fs/usb0/DIAGINSTALL.TXT'
ok "при первой установке журналы не собираются" '[ ! -d /fs/usb0/DIAGLOG ]'
ok "флеш снова только для чтения" 'tail -1 /tmp/mounts | grep -q -- "-ur"'
echo журнал >/mnt/hbdebug/diag/log.txt; run; ok "вторая вставка: журнал, без перезагрузки" '[ $(rb) = 1 ] && grep -q журнал /fs/usb0/DIAGLOG/1/diag.txt && grep -q syslog /fs/usb0/DIAGLOG/1/slog.txt && cmp -s /fs/usb0/DIAGLOG/1/core/a.core /mnt/hbdebug/core/a.core && cmp -s /fs/usb0/DIAGLOG/1/cpl/cicplay.log /mnt/hbdebug/cpl/logs/cicplay.log && [ -f /fs/usb0/DIAGLOG/1/cpl/plugin.log ] && [ -f /mnt/hbdebug/cpl/logs/plugin.log ] && grep -q "LOGS_DONE files 4, errors 0" /fs/usb0/DIAGINSTALL.TXT && [ ! -f /mnt/hbdebug/diag/log.txt ] && grep -q PLUGIN_SAME /fs/usb0/DIAGINSTALL.TXT'
echo ещё >/mnt/hbdebug/diag/log.txt; run; ok "второй журнал" 'grep -q ещё /fs/usb0/DIAGLOG/2/diag.txt'
mv /mnt/hbdebug/cpl/logs /mnt/hbdebug/cpl/l2; mv /mnt/hbdebug/core /mnt/hbdebug/c2; run; ok "журналов нет совсем" 'grep -q "LOGS_DONE files 0, errors 0" /fs/usb0/DIAGINSTALL.TXT && grep -q "^DONE" /fs/usb0/DIAGINSTALL.TXT'; mv /mnt/hbdebug/cpl/l2 /mnt/hbdebug/cpl/logs; mv /mnt/hbdebug/c2 /mnt/hbdebug/core
mkdir /mnt/hbdebug/cpl/logs/dir.log; echo д >/mnt/hbdebug/diag/log.txt; for k in $(seq 4 30); do mkdir -p /fs/usb0/DIAGLOG/$k; done; run; ok "папки журналов кончились: журнал остался на CIC" 'grep -q LOGS_NO_DIR /fs/usb0/DIAGINSTALL.TXT && [ -f /mnt/hbdebug/diag/log.txt ] && grep -q "^DONE" /fs/usb0/DIAGINSTALL.TXT'; rmdir /mnt/hbdebug/cpl/logs/dir.log
echo x >>/fs/usb0/DIAG/ecu.txt; run; ok "новый каталог без перезагрузки" '[ $(rb) = 1 ] && cmp -s /fs/usb0/DIAG/ecu.txt /mnt/hbdebug/diag/ecu.txt'
echo v2 >>/fs/usb0/DIAG/DGPlugin.so; run; ok "новая версия" '[ $(rb) = 2 ] && cmp -s $P/DGN/DGPlugin.so /fs/usb0/DIAG/DGPlugin.so'
echo v3 >>/fs/usb0/DIAG/DGPlugin.so; touch /tmp/noremount; run; ok "флеш не открылась на запись" '[ $(rb) = 2 ] && grep -q REMOUNT_NO_CHANGE /fs/usb0/DIAGINSTALL.TXT && ! cmp -s $P/DGN/DGPlugin.so /fs/usb0/DIAG/DGPlugin.so'; rm /tmp/noremount
rm -f $P/DGN/DGPlugin.so; mkdir $P/DGN/DGPlugin.so; run; ok "запись плагина не удалась: нет манифеста, нет перезагрузки" '[ $(rb) = 2 ] && [ ! -f $P/DGN/DGPlugin.manifest ] && grep -q PLUGIN_NOT_INSTALLED /fs/usb0/DIAGINSTALL.TXT'; rm -f $P/DGN/DGPlugin.so/*; rmdir $P/DGN/DGPlugin.so
run; ok "после сбоя ставится заново" '[ $(rb) = 3 ] && [ -f $P/DGN/DGPlugin.manifest ]'
printf '#!/bin/sh\necho "x 1000 990 100 99%% /"\n' >/usr/local/bin/df; chmod 755 /usr/local/bin/df; cp /usr/local/bin/df /bin/df.t; mv /bin/df /bin/df.real; cp /bin/df.t /bin/df; echo v4 >>/fs/usb0/DIAG/DGPlugin.so; run; ok "мало места во флеше" '[ $(rb) = 3 ] && grep -q FLASH_FULL /fs/usb0/DIAGINSTALL.TXT'; mv /bin/df.real /bin/df
ok "CarPlay не тронут" '[ "$sum0" = "$(cat $P/CPL/* /mnt/hbdebug/cpl/dspload /mnt/hbdebug/cpl/lib* /mnt/hbdebug/cpl/logs/* | md5sum)" ]'
echo посл >/mnt/hbdebug/diag/log.txt; sh /tmp/rem.sh; ok "удаление" '[ $(rb) = 4 ] && [ ! -d $P/DGN ] && [ ! -d /mnt/hbdebug/diag ] && [ ! -d /mnt/hbuser/x/ro/Plugins/DGN ] && grep -q посл /fs/usb0/DIAGLOG-LAST.TXT && [ "$sum0" = "$(cat $P/CPL/* /mnt/hbdebug/cpl/dspload /mnt/hbdebug/cpl/lib* /mnt/hbdebug/cpl/logs/* | md5sum)" ]'
sh /tmp/rem.sh; ok "удаление второй раз: без перезагрузки" '[ $(rb) = 4 ]'
echo "Установщик: ошибок $F"; exit $F
