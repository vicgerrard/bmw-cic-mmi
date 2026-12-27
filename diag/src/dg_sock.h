/* dg_sock.h: the operating system under dg_moip.h and dg_core.h (QNX 6.3: libc, and libsocket, which HmiMain has
 * loaded already). The host test has its own instead: a simulated car, clock and files. */
#ifndef DG_SOCK_H
#define DG_SOCK_H
#include <sys/types.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static long dg_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)((unsigned long)t.tv_sec * 1000UL + (unsigned long)(t.tv_nsec / 1000000L));
}
static void dg_sleep_ms(long ms) {
    struct timespec t;
    t.tv_sec = ms / 1000; t.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&t, 0);
}
static void* dg_alloc(unsigned n) { return malloc(n); }
static void dg_free(void* p) { free(p); }

/* Ready to read (or write) within ms: 1, 0 not, -1 error. */
static int dg_sock_wait(int s, int writing, long ms) {
    fd_set set;
    struct timeval t;
    if (ms < 0) ms = 0;
    t.tv_sec = ms / 1000; t.tv_usec = (ms % 1000) * 1000;
    FD_ZERO(&set); FD_SET(s, &set);
    int r = select(s + 1, writing ? 0 : &set, writing ? &set : 0, 0, &t);
    return r > 0 ? 1 : r < 0 && errno != EINTR ? -1 : 0;
}
static int dg_sock_open(int port, long deadline) {
    struct sockaddr_in a;
    unsigned i;
    int s = socket(AF_INET, SOCK_STREAM, 0), e = 0;
    if (s < 0) return -1;
    if (s >= FD_SETSIZE) { close(s); return -1; }
    fcntl(s, F_SETFD, FD_CLOEXEC);      /* HmiMain's plugins start programs: none inherits it */
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    for (i = 0; i < sizeof a; ++i) ((char*)&a)[i] = 0;
    a.sin_family = AF_INET;
    a.sin_port = (unsigned short)(((port & 0xFF) << 8) | ((port >> 8) & 0xFF));   /* network order, little-endian CPU */
    a.sin_addr.s_addr = 0x0100007FUL;   /* 127.0.0.1: this CIC, never another host */
    if (connect(s, (struct sockaddr*)&a, sizeof a) == 0) return s;
    if (errno == EINPROGRESS) {
        while (!dg_cancel && (long)((unsigned long)deadline - (unsigned long)dg_now()) > 0) {
            int r = dg_sock_wait(s, 1, 100);
            if (r < 0) break;
            if (!r) continue;
            socklen_t n = sizeof e;
            if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&e, &n) == 0 && e == 0) return s;
            break;
        }
    }
    close(s);
    return -1;
}
static int dg_sock_send(int s, const unsigned char* b, unsigned n, long deadline) {
    while (n) {
        int r = send(s, (const char*)b, n, 0);
        if (r > 0) { b += r; n -= (unsigned)r; continue; }
        if (r == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) return 0;
        long left = (long)((unsigned long)deadline - (unsigned long)dg_now());
        if (left <= 0 || dg_sock_wait(s, 1, left < 100 ? left : 100) < 0) return 0;
    }
    return 1;
}
static int dg_sock_recv(int s, unsigned char* b, unsigned cap, long wait_ms) {
    int r = dg_sock_wait(s, 0, wait_ms);
    if (r <= 0) return r;
    r = recv(s, (char*)b, cap, 0);
    if (r > 0) return r;
    return r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
}
static void dg_sock_close(int s) { close(s); }

static char* dg_read_file(const char* path) {
    int f = open(path, O_RDONLY);
    char* b = 0;
    if (f < 0) return 0;
    long n = lseek(f, 0, SEEK_END);
    if (n > 0 && n <= 512 * 1024 && lseek(f, 0, SEEK_SET) == 0 && (b = (char*)malloc((unsigned)n + 1)) != 0) {
        long k = 0;
        while (k < n) {
            int r = read(f, b + k, (unsigned)(n - k));
            if (r <= 0) break;
            k += r;
        }
        b[k] = 0;
        if (k != n) { free(b); b = 0; }
    }
    close(f);
    return b;
}
/* DG_DIR/log.txt, always written: what was asked and answered in the last scans (worker thread only). Over 256 KB it
 * starts afresh, at the start of a scan. A full disk or a missing folder just means no log. */
static void dg_log_line(const char* s, unsigned n) {
    int f = open(DG_DIR "/log.txt", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (f < 0) return;
    write(f, s, n);
    close(f);
}
static void dg_log_start(void) {
    int f = open(DG_DIR "/log.txt", O_WRONLY);
    if (f < 0) return;
    long n = lseek(f, 0, SEEK_END);
    close(f);
    if (n > 256 * 1024) unlink(DG_DIR "/log.txt");
}
#endif
