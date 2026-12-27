/* dg_sock.h против настоящего TCP-сервера и настоящих файлов в контейнере. */
extern "C" {
#include <stddef.h>
#include <time.h>
#include <stdlib.h>
void out(const char* f, ...);
}
#include "os.h"
int errno_;
#define DG_DIR "/tmp/diag"
static volatile int dg_cancel = 0;
#include "../src/dg_sock.h"
static int fails; 
#define CHECK(c) do { long d_ = 0; if (!(c)) { ++fails; out("  ОШИБКА строка %d: %s (errno %d)\n", __LINE__, #c, errno_); } (void)d_; } while (0)
static void nap(int ms) { dg_sleep_ms(ms); }
static void server(int mode) {           /* процесс-сервер: один клиент */
    struct sockaddr_in a; for (unsigned i = 0; i < sizeof a; ++i) ((char*)&a)[i] = 0; a.sin_family = 2; a.sin_port = 0xD827; a.sin_addr.s_addr = 0x0100007F;   /* 10200 */
    int one = 1, l = socket(2, 1, 0); skc(14, l, 1, 2, (long)&one, 4); if (bind(l, (struct sockaddr*)&a, sizeof a) || listen(l, 1)) sys5(1, 9, 0, 0);
    int c = accept(l); static char b[300000]; int n = 0;
    if (mode == 1) { while (n < 5) { int r = read(c, b + n, 100); if (r <= 0) break; n += r; } nap(150); write(c, "ab", 2); nap(150); write(c, "cdef", 4); nap(100); }
    if (mode == 2) { nap(600); while (n < 200000) { int r = read(c, b, sizeof b); if (r <= 0) break; n += r; } b[0] = n >> 16; b[1] = n >> 8; b[2] = n; write(c, b, 3); nap(100); }
    close(c); close(l); sys5(1, 0, 0, 0);
}
static int spawn(int mode) { int p = sys5(2, 0, 0, 0); if (!p) server(mode); nap(80); return p; }
extern "C" int main2(int, char**) {
    unsigned char b[64]; long t = dg_now();
    CHECK(dg_sock_open(10200, dg_now() + 2000) == -1); CHECK(dg_now() - t < 500);          /* никто не слушает */
    spawn(1); t = dg_now(); int s = dg_sock_open(10200, dg_now() + 2000); if (s < 0) { out("  ОШИБКА: нет соединения (errno %d)\n", errno_); sys5(1, 2, 0, 0); }
    t = dg_now(); CHECK(dg_sock_recv(s, b, 64, 100) == 0); t = dg_now() - t; CHECK(t >= 90 && t < 250);
    CHECK(dg_sock_send(s, (const unsigned char*)"hello", 5, dg_now() + 1000) == 1);
    int n = 0, r = 0; for (int i = 0; i < 20 && n < 6; ++i) { r = dg_sock_recv(s, b + n, 64 - n, 100); if (r < 0) break; n += r; } CHECK(n == 6 && b[0] == 'a' && b[5] == 'f');
    for (int i = 0; i < 10 && (r = dg_sock_recv(s, b, 64, 100)) == 0; ++i) {} CHECK(r == -1); dg_sock_close(s);      /* сервер закрыл */
    nap(100); spawn(2); s = dg_sock_open(10200, dg_now() + 2000); CHECK(s >= 0); static unsigned char big[200000]; t = dg_now();
    CHECK(dg_sock_send(s, big, sizeof big, dg_now() + 5000) == 1);                             /* больше буфера: ждёт, пока читают */
    for (n = 0; n < 3; ) { r = dg_sock_recv(s, b + n, 3 - n, 1000); if (r < 0) break; n += r; } CHECK(((b[0] << 16) | (b[1] << 8) | b[2]) == 200000); dg_sock_close(s);
    sys5(39, (long)DG_DIR, 0755, 0); CHECK(dg_read_file(DG_DIR "/none") == 0); dg_log_start();
    for (int i = 0; i < 3; ++i) dg_log_line("line\n", 5); char* f = dg_read_file(DG_DIR "/log.txt"); CHECK(f && f[0] == 'l' && f[14] == '\n' && f[15] == 0);
    for (int i = 0; i < 1400; ++i) dg_log_line((const char*)big, 200); dg_log_start(); CHECK(dg_read_file(DG_DIR "/log.txt") == 0);   /* > 256 КБ: заново */
    out("Сеть и файлы: ошибок %d\n", fails); return fails != 0;
}
