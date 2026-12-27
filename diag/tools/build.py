#!/usr/bin/env python3
"""Сборка плагина «Диагностика» (DGPlugin.so) для BMW CIC HIGH и флешки с ним.

python diag/tools/build.py --catalog КАТАЛОГ --out ПАПКА     (QNX_HOST, QNX_TARGET как у cpl/tools/build.py)
Инструменты и проверки те же, что у CarPlay (cpl/tools/build.py); CarPlay не собирается и не меняется.
Результат: ПАПКА/usb/ - содержимое отдельной флешки:
  copie_scr.sh   закодированный установщик (diag/installer/copie_scr.plain.sh)
  DIAG/          DGPlugin.so, .xml, .manifest, dspload (сравнение файлов и перезагрузка), ecu.txt, dtc/, VERSION"""
import argparse, importlib.util, json, os, shutil, subprocess, sys, time
from pathlib import Path
sys.dont_write_bytecode = True
sys.stdout.reconfigure(encoding='utf-8')
DIAG = Path(__file__).resolve().parents[1]; REPO = DIAG.parent
spec = importlib.util.spec_from_file_location('cpl_build', REPO / 'cpl/tools/build.py')
cb = importlib.util.module_from_spec(spec); spec.loader.exec_module(cb)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--catalog', required=True); ap.add_argument('--out', required=True)
    a = ap.parse_args()
    start, out, cat = time.time(), Path(a.out).resolve(), Path(a.catalog).resolve()
    b = out / 'build'; (b / 'stubs').mkdir(parents=True, exist_ok=True)
    t = cb.Tool()
    src = DIAG / 'src/DGPlugin.cpp'; o = b / 'DGPlugin.o'
    print(t.run('ntosh-g++-3.3.5', ['-m4', '-ml', '-D_QNX_SOURCE', '-fPIC', '-Os', '-Wall', '-fno-exceptions', '-fno-rtti',
          '-fcheck-new', cb.random_seed(src), '-c', cb.rel(src), '-o', o]).strip())
    libs = [cb.stub_lib(t, b / 'stubs', p['soname'], set(p['symbols']))
            for p in json.loads((cb.ROOT / 'tools/link_providers.json').read_text()) if p['soname'] != 'libc.so.2']
    so = b / 'DGPlugin.so'
    t.run('ntosh-ld', ['-EL', '-shared', '-Bsymbolic', '-soname', 'DGPlugin.so', '-z', 'defs', '-o', so, o] + cb.libgcc_sfuncs(t, b) + libs
          + [t.target / 'shle/lib/libsocket.so.2', t.target / 'shle/lib/libc.so.2',
             t.host / 'usr/lib/gcc-lib/sh-unknown-nto-qnx6.3.0/3.3.5/pic/libgcc.a'])
    t.run('ntosh-strip', ['--strip-unneeded', so])
    cb.check_no_imported_sfuncs(so)
    dspload = cb.build_dspload(t, b)
    usb = out / 'usb'
    if usb.exists(): shutil.rmtree(usb)
    pay = usb / 'DIAG'; (pay / 'dtc').mkdir(parents=True)
    for f in (so, dspload, DIAG / 'src/DGPlugin.xml', DIAG / 'src/DGPlugin.manifest', cat / 'ecu.txt'): shutil.copyfile(f, pay / f.name)
    for f in sorted((cat / 'dtc').glob('*.txt')): shutil.copyfile(f, pay / 'dtc' / f.name)
    ver = (DIAG / 'src/dg_version.h').read_text().split('"')[1]
    (pay / 'VERSION').write_bytes((ver + '\n').encode())
    # Синтаксис на той же оболочке, что в CIC (PD KSH 5.2.14): у неё свои встроенные псевдонимы (stop, type, r...).
    for name in ('copie_scr.plain.sh', 'remove_copie_scr.plain.sh'):
        r = subprocess.run([str(t.bin / cb.exe('ksh')), '-n', name], cwd=DIAG / 'installer', env={**t.env, 'SHELL': '/bin/ksh'}, capture_output=True, text=True, timeout=30)
        if r.returncode or r.stderr: raise SystemExit(f'{name}: {r.stderr}')
    sys.path.insert(0, str(cb.AA / 'tools'))
    from encdec_sh import transform
    for name, d in (('copie_scr.plain.sh', usb), ('remove_copie_scr.plain.sh', out / 'usb-remove')):
        plain = (DIAG / 'installer' / name).read_bytes().replace(b'\r\n', b'\n')
        d.mkdir(exist_ok=True); enc = transform(plain); assert transform(enc) == plain
        (d / 'copie_scr.sh').write_bytes(enc)
    cb.check_no_host_paths(usb, out)
    if os.name == 'nt': cb.remove_stackdumps(start)
    print(f'DGPlugin {ver}: .so {so.stat().st_size} байт, файлов на флешке {sum(f.is_file() for f in usb.rglob("*"))}, '
          f'{sum(f.stat().st_size for f in usb.rglob("*") if f.is_file()) // 1024} КБ: {usb}')


if __name__ == '__main__':
    main()
