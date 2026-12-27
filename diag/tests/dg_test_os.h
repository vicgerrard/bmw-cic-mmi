/* Вместо QNX: часы, файлы, поток и сокет теста (test.cpp). */
#include <pthread.h>
#define RTLD_NOW 2
static void* dlopen(const char*, int);
static void* dlsym(void*, const char*);
static int t_lock(pthread_mutex_t*);
static int t_unlock(pthread_mutex_t*);
#define pthread_mutex_lock t_lock
#define pthread_mutex_unlock t_unlock
static int t_create(pthread_t*, const pthread_attr_t*, void* (*)(void*), void*);
#define pthread_create t_create
static int pthread_detach(pthread_t) { return 0; }
static void dg_sleep_ms(long);
static void* dg_alloc(unsigned n);
static void dg_free(void* p);
static char* dg_read_file(const char* path);
static void dg_log_line(const char* s, unsigned n);
static void dg_log_start(void) {}
