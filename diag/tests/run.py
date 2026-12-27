"""Проверка плагина «Диагностика» на ПК: QNX gcc под x86, запуск в контейнере alpine без сети.
python run.py КАТАЛОГ_ТЕКСТОВ [РАБОЧАЯ_ПАПКА]   (audio-sim: мини-libc прошлых проверок, C:/bmw/cic-build/audio-sim)"""
import io, os, re, subprocess, sys, tarfile
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8')
here = Path(__file__).resolve().parent; cat = Path(sys.argv[1]).resolve(); work = Path(sys.argv[2] if len(sys.argv) > 2 else 'C:/bmw/cic-build/diag-sim').resolve()
work.mkdir(parents=True, exist_ok=True); sim = Path('C:/bmw/cic-build/audio-sim'); f = lambda p: str(p).replace('\\', '/')
files = [cat / 'ecu.txt'] + [cat / 'dtc' / (n + '.txt') for n in ('D62M57B0', 'DXC8_P', 'CAS', 'KOMB60', 'LM_AHL_2', 'KBM_60', 'IHKA60_2', 'RLS_E65', 'DWA_E65', 'CIDR_70', 'CICR')]
esc = lambda b: ''.join(chr(c) if 32 <= c < 127 and c not in (34, 92, 63) else '\\%03o' % c for c in b)
data = ''
for i, p in enumerate(files):
    data += f'static const char kF{i}[] =\n' + '\n'.join('"' + esc(l) + '"' for l in p.read_bytes().splitlines(True)) + ';\n'
data += 'static const struct { const char* name; const char* data; } kFiles[] = {' + ', '.join(f'{{DG_DIR "/{p.relative_to(cat).as_posix()}", kF{i}}}' for i, p in enumerate(files)) + '};\n'
real = Path('C:/bmw/cic-build/diag-car/20261223-2229-scan1.txt'); idn, flt = {}, {}      # журнал с машины, в репозиторий не кладётся
for m in re.finditer(r'(?m)^\d+ (ident|faults) ([0-9A-F]{2}): ([0-9A-F ]+)$', real.read_text() if real.is_file() else ''): (idn if m[1] == 'ident' else flt)[m[2]] = bytes.fromhex(m[3])
arr = lambda b: '{' + ','.join(map(str, b)) + '}'
data += 'static const struct { int addr; unsigned ni, nf; unsigned char ident[80], faults[60]; } kReal[] = {' + (', '.join(f'{{0x{a}, {len(idn[a])}, {len(flt[a])}, {arr(idn[a])}, {arr(flt[a])}}}' for a in idn if a in flt) or '{0, 0, 0, {0}, {0}}') + '};\n'
(work / 'catalog_data.h').write_text(data, encoding='ascii', newline='\n')
Q = 'C:/QNX630/host/win32/x86'; env = dict(os.environ, QNX_HOST=Q, QNX_TARGET='C:/QNX630/target/qnx6')
inc = ['-ffreestanding', '-fno-builtin', '-nostdinc', '-I' + f(sim / 'inc'), '-I' + f(sim), '-I.', '-I' + f(here), '-I' + f(here.parent / 'src')]
def run(cmd):
    err = b''
    for _ in range(8):
        try: r = subprocess.run(cmd, cwd=work, env=env, capture_output=True, timeout=60)
        except subprocess.TimeoutExpired: continue
        if r.returncode == 0: return r.stderr.decode('utf-8', 'replace')
        err = r.stderr
        if b'error' in err and b'fork' not in err and b'heap allocated' not in err or b'undefined' in err: break
    sys.exit(err.decode('utf-8', 'replace')[-5000:])
w = run([Q + '/usr/bin/ntox86-g++-3.3.5.exe' if Path(Q + '/usr/bin/ntox86-g++-3.3.5.exe').exists() else Q + '/usr/bin/ntox86-gcc-3.3.5.exe', '-x', 'c++', '-fno-exceptions', '-fno-rtti', '-fcheck-new', '-O1', '-Wall', '-Wno-unused', *inc, '-c', f(here / 'test.cpp'), '-o', 'test.o'])
print(w[-3000:])
run([Q + '/usr/bin/ntox86-gcc-3.3.5.exe', '-std=gnu99', '-O1', *inc, '-c', f(sim / 'mini.c'), '-o', 'mini.o'])
run([Q + '/usr/bin/ntox86-ld.exe', '-static', '-o', 'test.elf', 'test.o', 'mini.o', Q + '/usr/lib/gcc-lib/i386-pc-nto-qnx6.3.0/3.3.5/libgcc.a'])
for p in work.glob('*.stackdump'): p.unlink()
b = io.BytesIO(); t = tarfile.open(fileobj=b, mode='w'); t.add(work / 'test.elf', 'test.elf'); t.close()
r = subprocess.run(['docker', 'run', '--rm', '-i', '--network', 'none', 'alpine:latest', 'sh', '-c', 'cd /tmp && tar xf - && chmod +x test.elf && timeout 40 ./test.elf'], input=b.getvalue(), capture_output=True, timeout=75)
print(r.stdout.decode('utf-8', 'replace')[-9000:]); print(r.stderr.decode('utf-8', 'replace')[-800:]); print('exit', r.returncode); sys.exit(r.returncode)
