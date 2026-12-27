/* Системные вызовы Linux i386 под именами, которыми пользуется dg_sock.h: только для проверки в контейнере. */
#ifndef OS_H
#define OS_H
#include <stddef.h>
#include <time.h>
#undef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1   /* у QNX это 2 */
#define O_RDONLY 0
#define O_WRONLY 1
#define O_CREAT 0100
#define O_APPEND 02000
#define O_NONBLOCK 04000
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define FD_CLOEXEC 1
#define SEEK_SET 0
#define SEEK_END 2
#define EINTR 4
#define EAGAIN 11
#define EWOULDBLOCK 11
#define EINPROGRESS 115
#define AF_INET 2
#define SOCK_STREAM 1
#define SOL_SOCKET 1
#define SO_ERROR 4
#define FD_SETSIZE 1024
typedef unsigned socklen_t;
struct timeval { long tv_sec, tv_usec; };
typedef struct { unsigned long b[32]; } fd_set;
#define FD_ZERO(s) do { for (int k_ = 0; k_ < 32; ++k_) (s)->b[k_] = 0; } while (0)
#define FD_SET(f, s) ((s)->b[(f) / 32] |= 1UL << ((f) % 32))
struct sockaddr { unsigned short sa_family; char d[14]; };
struct in_addr { unsigned long s_addr; };
struct sockaddr_in { unsigned short sin_family, sin_port; struct in_addr sin_addr; char z[8]; };
#undef ETIMEDOUT
extern int errno_;
#undef errno
#define errno errno_
static int sys5(int n, long a, long b, long c, long d = 0, long e = 0) { int r; __asm__ volatile("push %%ebx; mov %2,%%ebx; int $0x80; pop %%ebx" : "=a"(r) : "0"(n), "r"(a), "c"(b), "d"(c), "S"(d), "D"(e) : "memory"); if (r < 0 && r > -4096) { errno_ = -r; return -1; } return r; }
static int skc(int n, long a, long b, long c, long d = 0, long e = 0) { long v[5]; v[0] = a; v[1] = b; v[2] = c; v[3] = d; v[4] = e; return sys5(102, n, (long)v, 0); }
static int open(const char* p, int f, int m = 0) { return sys5(5, (long)p, f, m); }
static int close(int f) { return sys5(6, f, 0, 0); }
static int read(int f, void* b, unsigned n) { return sys5(3, f, (long)b, n); }
static int write(int f, const void* b, unsigned n) { return sys5(4, f, (long)b, n); }
static int unlink(const char* p) { return sys5(10, (long)p, 0, 0); }
static long lseek(int f, long o, int w) { return sys5(19, f, o, w); }
static int fcntl(int f, int c, long a) { return sys5(55, f, c, a); }
static int select(int n, fd_set* r, fd_set* w, fd_set* x, struct timeval* t) { return sys5(142, n, (long)r, (long)w, (long)x, (long)t); }
#define nanosleep nanosleep_
static int nanosleep_(const struct timespec* a, struct timespec* b) { return sys5(162, (long)a, (long)b, 0); }
static int clock_gettime_(int c, struct timespec* t) { return sys5(265, c, (long)t, 0); }
#define clock_gettime clock_gettime_
static int socket(int a, int b, int c) { return skc(1, a, b, c); }
static int bind(int s, const struct sockaddr* a, int n) { return skc(2, s, (long)a, n); }
static int connect(int s, const struct sockaddr* a, int n) { return skc(3, s, (long)a, n); }
static int listen(int s, int n) { return skc(4, s, n, 0); }
static int accept(int s) { return skc(5, s, 0, 0); }
static int send(int s, const char* b, unsigned n, int f) { return skc(9, s, (long)b, n, f | 0x4000); }
static int recv(int s, char* b, unsigned n, int f) { return skc(10, s, (long)b, n, f); }
static int getsockopt(int s, int l, int o, char* v, socklen_t* n) { return skc(15, s, l, o, (long)v, (long)n); }
#endif
