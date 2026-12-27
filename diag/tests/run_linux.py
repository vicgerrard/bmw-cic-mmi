"""Сеть (sock_test.cpp) и установщик (install_test.sh) в контейнере alpine без сети. python run_linux.py USB_ПАПКА [РАБОЧАЯ]"""
import io, os, subprocess, sys, tarfile
from pathlib import Path
sys.stdout.reconfigure(encoding='utf-8')
h = Path(__file__).resolve().parent; usb = Path(sys.argv[1]).resolve(); w = Path(sys.argv[2] if len(sys.argv) > 2 else 'C:/bmw/cic-build/diag-sim'); w.mkdir(exist_ok=True)
sim = Path('C:/bmw/cic-build/audio-sim'); f = lambda p: str(p).replace('\\', '/'); Q = 'C:/QNX630/host/win32/x86'; env = dict(os.environ, QNX_HOST=Q, QNX_TARGET='C:/QNX630/target/qnx6')
def run(c):
    for _ in range(8):
        r = subprocess.run(c, cwd=w, env=env, capture_output=True, timeout=60)
        if r.returncode == 0: return
        if b'error' in r.stderr and b'heap alloc' not in r.stderr: break
    sys.exit(r.stderr.decode('utf-8', 'replace')[-4000:])
run([Q + '/usr/bin/ntox86-gcc-3.3.5.exe', '-x', 'c++', '-fno-exceptions', '-fno-rtti', '-O1', '-w', '-ffreestanding', '-fno-builtin', '-nostdinc', '-I' + f(h / 'linux'), '-I' + f(sim / 'inc'), '-c', f(h / 'sock_test.cpp'), '-o', 'sock.o'])
run([Q + '/usr/bin/ntox86-gcc-3.3.5.exe', '-std=gnu99', '-O1', '-ffreestanding', '-fno-builtin', '-nostdinc', '-I' + f(sim / 'inc'), '-I' + f(sim), '-c', f(sim / 'mini.c'), '-o', 'mini2.o'])
run([Q + '/usr/bin/ntox86-ld.exe', '-static', '-o', 'sock.elf', 'sock.o', 'mini2.o', Q + '/usr/lib/gcc-lib/i386-pc-nto-qnx6.3.0/3.3.5/libgcc.a'])
for p in w.glob('*.stackdump'): p.unlink()
b = io.BytesIO(); t = tarfile.open(fileobj=b, mode='w'); t.add(w / 'sock.elf', 'sock.elf'); t.add(usb, 'usb'); t.add(h / 'install_test.sh', 'it.sh')
t.add(h.parent / 'installer/copie_scr.plain.sh', 'inst.sh'); t.add(h.parent / 'installer/remove_copie_scr.plain.sh', 'rem.sh'); t.close()
r = subprocess.run(['docker', 'run', '--rm', '-i', '--network', 'none', 'alpine:latest', 'sh', '-c', 'cd /tmp && tar xf - && chmod +x sock.elf && timeout 30 ./sock.elf; a=$?; timeout 60 sh it.sh; b=$?; exit $((a+b))'], input=b.getvalue(), capture_output=True, timeout=110)
print(r.stdout.decode('utf-8', 'replace')[-5000:], r.stderr.decode('utf-8', 'replace')[-1500:]); print('exit', r.returncode); sys.exit(r.returncode)
