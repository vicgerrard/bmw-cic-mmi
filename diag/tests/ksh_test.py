"""Установщик и удаление на PD KSH v5.2.14 из QNX 6.3 (та же оболочка, что в CIC): синтаксис и работа.
Команд CIC (mount, sloginfo, df, chmod...) на Windows нет: их заменяют функции ksh, диски - папки. python ksh_test.py"""
import os, subprocess, sys, tempfile
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8')
INST = Path(__file__).resolve().parents[1] / 'installer'
BIN = Path('C:/QNX630/host/win32/x86/usr/bin'); KSH = str(BIN / 'ksh.exe')
env = {**os.environ, 'PATH': str(BIN), 'SHELL': '/bin/ksh'}      # иначе путь Git Bash в SHELL включает ограниченный режим
bad = 0
PRE = '''chmod() { return 0; }
sync() { return 0; }
rmdir() { echo "rmdir: not found" >&2; return 127; }      # в CIC её нет
sloginfo() { echo syslog; }
df() { echo "x 1000 500 $FREE 10% /"; }
mount() { [ -n "$NOMOUNT" ] && return 1; echo "$*" >>R/mounts; }
dspl() {
    case "$1" in
    verify) [ -f "$2" ] && [ -f "$3" ] && [ "$(cat "$2")" = "$(cat "$3")" ] ;;
    sysreboot) echo reboot >>R/reboots ;;
    esac
}
'''


def ksh(args, cwd, extra=()):
    for _ in range(4):      # cygwin из QNX 6.3 иногда не запускает дочерний процесс
        try: r = subprocess.run([KSH, *args], cwd=cwd, env={**env, **dict(extra)}, capture_output=True, timeout=25)
        except subprocess.TimeoutExpired: continue
        if b'heap allocated' not in r.stderr and b'died' not in r.stderr: return r
    sys.exit('ksh не запускается')


def check(what, ok, d):
    global bad
    print('  ', 'да ' if ok else 'НЕТ', what)
    if not ok:
        bad += 1
        for n in ('DIAGINSTALL.TXT', 'DIAGREMOVE.TXT'):
            p = d / 'R/usb' / n
            if p.is_file(): print('      ' + p.read_text(errors='replace').replace('\n', '\n      '))


def main():
    d = Path(tempfile.mkdtemp(prefix='dgksh'))
    for n in ('copie_scr.plain.sh', 'remove_copie_scr.plain.sh'):
        s = (INST / n).read_text(encoding='utf-8'); (d / n).write_text(s, encoding='utf-8', newline='\n')
        r = ksh(['-n', n], d); check('синтаксис ' + n + ' ' + r.stderr.decode('utf-8', 'replace').strip(), r.returncode == 0 and not r.stderr, d)
        s = s.replace('/fs/usb0', 'R/usb').replace('/mnt/', 'R/mnt/').replace('/tmp/dg_dspload', 'dspl').replace('PATH=/bin:', 'XPATH=/bin:').replace('export PATH', ':')
        (d / ('t_' + n)).write_text(PRE + s, encoding='utf-8', newline='\n')
    u, m = d / 'R/usb', d / 'R/mnt'; plug = m / 'EFS_RO/Hmi/data/ro/Plugins'
    for p in (u / 'DIAG/dtc', plug / 'CPL', m / 'hbdebug/cpl/logs', m / 'hbdebug/core', m / 'hbuser/x/ro/Plugins'): p.mkdir(parents=True)
    w = lambda p, t: p.write_text(t, newline='\n')
    for n in ('dspload', 'DGPlugin.so', 'DGPlugin.xml', 'DGPlugin.manifest', 'ecu.txt', 'VERSION', 'dtc/A.txt', 'dtc/B.txt'): w(u / 'DIAG' / n, n + '\n')
    w(plug / 'CPL/CPPlugin.so', 'cpl\n'); w(m / 'hbdebug/cpl/logs/cicplay.log', 'big\n'); w(m / 'hbdebug/cpl/logs/plugin.log', 'pl\n'); w(m / 'hbdebug/core/a.core', 'c\n')
    rb = lambda: (d / 'R/reboots').read_text().count('reboot') if (d / 'R/reboots').is_file() else 0
    rep = lambda: (u / 'DIAGINSTALL.TXT').read_text(errors='replace'); I, D = plug / 'DGN', m / 'hbdebug/diag'
    run = lambda n='t_copie_scr.plain.sh', **k: ksh([n], d, {'FREE': '9000', **k}.items())
    run(NOMOUNT='1'); check('флеш не открылась на запись: сообщение, без плагина и перезагрузки', 'INSTALL_STOPPED REMOUNT_NO_CHANGE' in rep() and not I.exists() and rb() == 0, d)
    run(FREE='100'); check('мало места: сообщение, без плагина', 'INSTALL_STOPPED FLASH_FULL' in rep() and not I.exists() and rb() == 0, d)
    run(); check('установка и одна перезагрузка', all((I / f'DGPlugin.{x}').is_file() for x in ('so', 'xml', 'manifest')) and (D / 'dtc/B.txt').is_file() and 'PLUGIN_INSTALLED' in rep() and rb() == 1 and not (u / 'DIAGLOG').exists() and (m / 'hbuser/x/ro/Plugins/DGN/DGPlugin.manifest').is_file(), d)
    check('флеш закрыта на запись', (d / 'R/mounts').read_text().split('\n')[-2].startswith('-ur'), d)
    w(D / 'log.txt', 'scan\n'); run(); L = u / 'DIAGLOG/1'
    check('вторая вставка: все журналы, без перезагрузки', rb() == 1 and all((L / x).is_file() for x in ('diag.txt', 'slog.txt', 'core/a.core', 'cpl/plugin.log', 'cpl/cicplay.log')) and not (D / 'log.txt').exists() and (m / 'hbdebug/cpl/logs/cicplay.log').is_file() and 'LOGS_DONE files 4, errors 0' in rep() and 'PLUGIN_SAME' in rep() and 'DONE\n' in rep(), d)
    run('t_remove_copie_scr.plain.sh'); check('удаление', not I.exists() and not D.exists() and (plug / 'CPL/CPPlugin.so').is_file() and (m / 'hbdebug/cpl/logs/cicplay.log').is_file() and rb() == 2, d)
    print('ksh: ошибок', bad); return bad


if __name__ == '__main__':
    sys.exit(main())
