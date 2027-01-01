/* Проверка плагина «Диагностика» на ПК: настоящий код (DGPlugin.cpp, dg_moip.h, dg_core.h) против имитации службы
 * MoIP и блоков машины на уровне байтов и против заглушек HmiMain. Часы ненастоящие. */
extern "C" {
#include <stddef.h>
#include <string.h>
void out(const char* f, ...);
void* malloc(size_t);
int snprintf(char*, size_t, const char*, ...);
}
#define DG_TEST 1
#include "../src/DGPlugin.cpp"
static int strcmp_(const char* a, const char* b) { while (*a && *a == *b) { ++a; ++b; } return (unsigned char)*a - (unsigned char)*b; }
static int memcmp_(const void* x, const void* y, unsigned n) { const unsigned char* a = (const unsigned char*)x; const unsigned char* b = (const unsigned char*)y; while (n--) if (*a++ != *b++) return 1; return 0; }
static void strcpy_(char* a, const char* b) { while ((*a++ = *b++)) {} }
static int five(int six) { return six ? 5 : 3; }
#include "catalog_data.h"        /* run.py: настоящий каталог, kFiles[] */

static int fails, checks;
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; out("  ОШИБКА строка %d: %s  ", __LINE__, #c); out(__VA_ARGS__); out("\n"); } } while (0)
static unsigned rnd_s = 1; static unsigned rnd(unsigned n) { rnd_s = rnd_s * 1103515245u + 12345u; return (rnd_s >> 16) % n; }

/* ---- часы, память, файлы, журнал ---- */
static long now_ms = 1000; static long dg_now(void) { return now_ms; }
static void dg_sleep_ms(long ms) { now_ms += ms; }
static int live; static void* dg_alloc(unsigned n) { unsigned* p = (unsigned*)malloc(n + 8); p[0] = 0xA110C; p[1] = n; ++live; memset(p + 2, 0xEE, n); return p + 2; }
static void dg_free(void* v) { if (!v) return; unsigned* p = (unsigned*)v - 2; CHECK(p[0] == 0xA110C, "двойное освобождение"); p[0] = 0xDEAD; memset(v, 0xDD, p[1]); --live; }
void* operator new(unsigned n) throw() { return malloc(n); }
void operator delete(void*) throw() {}
static int no_files;
static char* dg_read_file(const char* path) {
    if (no_files) return 0;
    for (unsigned i = 0; i < sizeof kFiles / sizeof kFiles[0]; ++i)
        if (!strcmp_(path, kFiles[i].name)) { unsigned n = strlen(kFiles[i].data); char* b = (char*)dg_alloc(n + 1); memcpy(b, kFiles[i].data, n + 1); return b; }
    return 0;
}
static char logs[60000]; static unsigned logn; static int log_print;
static void dg_log_line(const char* s, unsigned n) { if (logn + n < sizeof logs - 1) { memcpy(logs + logn, s, n); logn += n; logs[logn] = 0; } if (log_print) { char b[400]; memcpy(b, s, n); b[n] = 0; out("%s", b); } }
static int in_log(const char* s) { return strstr(logs, s) != 0; }

/* ---- замок: HmiMain нельзя вызывать, держа его ---- */
static int depth; static int t_lock(pthread_mutex_t*) { CHECK(depth == 0, "замок взят дважды"); ++depth; return 0; }
static int t_unlock(pthread_mutex_t*) { --depth; return 0; }
static void* (*job_fn)(void*); static int no_thread, threads;
static int t_create(pthread_t*, const pthread_attr_t*, void* (*fn)(void*), void*) { if (no_thread) return 11; CHECK(!job_fn, "два потока сразу"); job_fn = fn; ++threads; return 0; }
static void run_job() { void* (*f)(void*) = job_fn; if (f) { f(0); job_fn = 0; } }

/* ---- имитация машины ---- */
struct Ecu { int addr; unsigned char ident[80]; unsigned char faults[400]; int nf; int mode; int latency; };
enum { E_OK = 0, E_PENDING = 1, E_NRC = 2, E_LATE = 4, E_SILENT18 = 8, E_BUSY = 16, E_ODD_IDENT = 32, E_MOST = 64 };
static Ecu car[64]; static int ncar;
static struct { int refuse, net_off, no_registry, engine_testers, body_testers, error_if_absent, drop_after, drops, chunk, garbage, f2_deaf; } sim;
struct Ev { long at; unsigned n; unsigned char b[1300]; };
static Ev q[400]; static int qn; static unsigned char big[6000];
static int conn, sock_id, opens, tester, registered, asked, bad_requests; static unsigned char inbuf[256]; static unsigned inn;
static long hook_at; static void (*hook)();
static void push(long at, const unsigned char* b, unsigned n) { if (qn >= 400) return; int k = qn++; while (k > 0 && q[k - 1].at > at) { q[k] = q[k - 1]; --k; } q[k].at = at; q[k].n = n; memcpy(q[k].b, b, n); }
static int via;      /* модель 06/xx, которую спросили */
static void answer(int ecu, const unsigned char* p, unsigned n, long at, int op = 0x0C) {
    unsigned char f[1300]; unsigned L = 14 + n;
    f[0] = L >> 8; f[1] = L; f[2] = 2; f[3] = 0xDB; f[4] = f[5] = 0; f[6] = 6; f[7] = via; f[8] = 0; f[9] = 0x50; f[10] = op; f[11] = 0; f[12] = ecu; f[13] = tester;
    memcpy(f + 14, p, n); push(at, f, L);
}
static Ecu* ecu_at(int a) { for (int i = 0; i < ncar; ++i) if (car[i].addr == a) return &car[i]; return 0; }
static int is_ptcan(int a) { return a == 0x12 || a == 0x18 || a == 0x29 || a == 0x17; }
static void request(int model, const unsigned char* p, unsigned n) {
    via = model;
    long t = now_ms; unsigned char r[1300];
    ++asked;
    if (!((n == 4 && p[2] == 0x1A && p[3] == 0x80) || (n == 6 && p[2] == 0x18 && p[3] == 2 && p[4] == 0xFF && p[5] == 0xFF)) || p[0] != tester || !registered) { ++bad_requests; return; }
    int a = p[1]; Ecu* e = ecu_at(a);
    int reach = is_ptcan(a) ? sim.engine_testers : sim.body_testers, bit = tester == 0xF7 ? 1 : tester == 0xFA ? 2 : tester == 0xF4 ? 4 : tester == 0xF2 ? 8 : tester == 0xF1 ? 16 : 0;
    if (tester == 0xF2 && is_ptcan(a) && sim.f2_deaf > 0) { --sim.f2_deaf; return; }      /* первые запросы через F2 пропадают */
    if (!e || !(e->mode & E_MOST ? model == a : model == tester && (reach & bit))) { if (sim.error_if_absent) { r[0] = 0x20; r[1] = 0; answer(a, r, 2, t + 200, 0x0F); } return; }
    t += e->latency;
    if (e->mode & E_BUSY) for (int i = 1; i < 4; ++i) answer(a, r, 1, now_ms + i * 100 < t ? now_ms + i * 100 : t, 0x0B);
    { static const unsigned char other[] = {0x5A, 0x80, 1, 2, 3}; if (rnd(4) == 0) answer(0x7E, other, 5, t - 1); }        /* чужой ответ */
    if (p[2] == 0x1A) { memcpy(r, e->ident, 80); answer(a, r, e->mode & E_ODD_IDENT ? 6 : e->ident[79] ? e->ident[79] : 18, t); return; }
    if (e->mode & E_SILENT18) return;
    if (e->mode & E_NRC) { r[0] = 0x7F; r[1] = 0x18; r[2] = 0x11; answer(a, r, 3, t); return; }
    if (e->mode & E_PENDING) { r[0] = 0x7F; r[1] = 0x18; r[2] = 0x78; answer(a, r, 3, t); answer(a, r, 3, t + 4000); t += 8000; }
    if (e->mode & E_LATE) t += 3500;
    r[0] = 0x58; r[1] = e->nf; memcpy(r + 2, e->faults, e->nf * 3); answer(a, r, 2 + e->nf * 3, t);
}
static void got(const unsigned char* b, unsigned n) {
    memcpy(inbuf + inn, b, n); inn += n;
    while (inn >= 2) {
        unsigned L = inbuf[0] << 8 | inbuf[1]; if (L < 4) { ++bad_requests; inn = 0; return; } if (inn < L) return;
        const unsigned char* p = inbuf;
        static const unsigned char ver[] = {0, 8, 6, 0xDB, 0, 1, 0, 2}, ready[] = {0, 4, 1, 9};
        if (L == 8 && !memcmp_(p, ver, 8)) push(now_ms + 5, ver, 8);
        else if (L == 4 && !memcmp_(p, ready, 4)) {
            unsigned char st[4] = {0, 4, 3, 1}; push(now_ms + 10, st, 4);
            if (sim.garbage) { memset(big, 0x55, sizeof big); big[0] = 5000 >> 8; big[1] = 5000 & 255; big[2] = 2; big[3] = 0xDB; for (int i = 0; i < 5000; i += 1000) push(now_ms + 20, big + i, 1000); }
            if (!sim.no_registry) { static const unsigned char m[] = {0x36, 0x37, 0x3C, 0x3D, 0x4B, 0x62, 0x63, 0x92, 0xA0, 0xF2, 0xF4, 0xF7, 0xFA}; unsigned char r[80]; unsigned k = 12; memset(r, 0, sizeof r); r[2] = 2; r[3] = 0xDB; r[6] = 2; r[8] = 0x0A; r[9] = 1; r[10] = 0x0C;
                for (unsigned i = 0; i < sizeof m; ++i) { r[k] = 1; r[k + 1] = i; r[k + 2] = 6; r[k + 3] = m[i]; k += 4; } r[k] = 1; r[k + 1] = 3; r[k + 2] = 0x22; r[k + 3] = 1; k += 4; r[1] = k; push(now_ms + 60, r, k); }
            st[3] = sim.net_off ? 5 : 4; push(now_ms + 300, st, 4);
        } else if (L == 8 && p[2] == 1 && p[3] == 0 && p[4] == 5 && p[5] == 6 && p[7] == 0) {
            tester = p[6]; registered = 1;
            unsigned char r[17] = {0, 17, 2, 0xDB, 0, 0, 2, 0, 0x0A, 0, 0x0C, 0, 3, 1, 1, 6, 0}; r[16] = tester; push(now_ms + 40, r, 17);
        } else if (L > 14 && p[2] == 2 && p[3] == 0xDB && p[6] == 6 && (p[7] == tester || (p[7] == p[13] && p[7] < 0xE0)) && !p[8] && p[9] == 0x50 && !p[10] && !p[11]) request(p[7], p + 12, L - 12);
        else ++bad_requests;
        inn -= L; for (unsigned i = 0; i < inn; ++i) inbuf[i] = inbuf[i + L];
    }
}
static int dg_sock_open(int port, long) { CHECK(port == 10200, "порт"); ++opens; now_ms += 3; if (sim.refuse) return -1; CHECK(!conn, "второе соединение"); conn = 1; qn = 0; inn = 0; registered = 0; tester = 0; asked = 0; return ++sock_id; }
static void dg_sock_close(int s) { CHECK(conn && s == sock_id, "закрыт не тот"); conn = 0; }
static int dg_sock_send(int s, const unsigned char* b, unsigned n, long) { CHECK(conn && s == sock_id, "запись в закрытый"); got(b, n); return 1; }
static unsigned part;
static int dg_sock_recv(int s, unsigned char* b, unsigned cap, long wait) {
    CHECK(conn && s == sock_id && cap > 0 && wait >= 0, "recv cap %u wait %d", cap, (int)wait);
    if (hook && now_ms >= hook_at) { void (*h)() = hook; hook = 0; h(); }
    if (sim.drop_after && asked >= sim.drop_after && sim.drops > 0) { --sim.drops; return -1; }
    if (!qn || q[0].at > now_ms + wait) { now_ms += wait ? wait : 1; return 0; }
    if (q[0].at > now_ms) now_ms = q[0].at;
    unsigned n = q[0].n - part; if (n > cap) n = cap; if (sim.chunk && n > 1) { unsigned k = 1 + rnd(sim.chunk); if (k < n) n = k; }
    memcpy(b, q[0].b + part, n); part += n;
    if (part == q[0].n) { part = 0; for (int i = 1; i < qn; ++i) q[i - 1] = q[i]; --qn; }
    return (int)n;
}

/* ---- заглушки HmiMain ---- */
static char shown[300][700]; static char rows[300][40][500]; static int nrows[300]; static int events[20], nev, lang_db;
static void narrow(const unsigned short* w, char* t) { while (*w) { unsigned c = *w++; if (c < 0x80) *t++ = c; else if (c < 0x800) { *t++ = 0xC0 | c >> 6; *t++ = 0x80 | (c & 63); } else { *t++ = 0xE0 | c >> 12; *t++ = 0x80 | (c >> 6 & 63); *t++ = 0x80 | (c & 63); } } *t = 0; }
static void f_wide(void* s, const unsigned short* t) { unsigned n = 0; while (t[n]) ++n; unsigned short* c = (unsigned short*)malloc(2 * n + 2); memcpy(c, t, 2 * n + 2); *(void**)s = c; }
static void f_end(void* s) { *(void**)s = 0; }
static void f_text(bmw::PluginApp*, unsigned m, const void* s) { CHECK(!depth, "HmiMain под замком"); CHECK(m < 300, "модель"); narrow(*(unsigned short* const*)s, shown[m]); }
struct FMap { void* c[64]; int magic; };
static FMap fmaps[8]; static int nfm;
static void f_map(void* s, int) { FMap* m = &fmaps[nfm++]; memset(m, 0, sizeof *m); m->magic = 77; *(FMap**)s = m; }
static void** f_at(void* s, const unsigned* k) { FMap* m = *(FMap**)s; CHECK(m->magic == 77 && *k < 64, "ключ %u", *k); return &m->c[*k]; }
static void f_clear(void* s) { memset((*(FMap**)s)->c, 0, sizeof fmaps[0].c); }
static void f_table(void* s, void* map, unsigned cols) { CHECK(cols == 1, "столбцы"); *(void**)s = map; }
static unsigned long vt_text[4];
static void f_list(bmw::PluginApp*, unsigned m, const void* t) { CHECK(!depth, "HmiMain под замком"); FMap* map = **(FMap***)t; int n = 0; while (n < 40 && map->c[n]) { unsigned long* c = (unsigned long*)map->c[n]; CHECK(c[0] == (unsigned long)(vt_text + 2), "контейнер"); narrow((unsigned short*)c[1], rows[m][n]); ++n; } nrows[m] = n; }
static const unsigned char* parcel; static unsigned parcel_n;
static bool f_u8(const bmw::Parcel*, unsigned char& c) { if (!parcel_n) return false; c = *parcel++; --parcel_n; return true; }
static unsigned f_avail(const bmw::Parcel*) { return parcel_n; }
static struct { unsigned id, ev; Handler h; KeyHandler k; int map; } hs[40]; static int nhs;
static void f_onmap(bmw::PluginApp*, unsigned id, unsigned ev, const KeyHandler& k) { hs[nhs].id = id; hs[nhs].ev = ev; hs[nhs].k = k; hs[nhs++].map = 1; }
static unsigned long vt_db[4], vt_tdb[4], db_obj[2], sub_obj[2]; static unsigned long* sub_ptr;
static int hide_map, hide_list; static int strcmp__(const char* a, const char* b) { return strcmp_(a, b); }
static void* dlopen(const char*, int) { return (void*)1; }
static void* dlsym(void*, const char* n) {
    static const struct { const char* n; void* f; } t[] = {
        {"_ZN3bmw11BasicStringItEC1EPKt", (void*)&f_wide}, {"_ZN3bmw11BasicStringItED1Ev", (void*)&f_end}, {"_ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringItEE", (void*)&f_text},
        {"_ZN3bmw3MapIjNS_7VariantEEC1Ei", (void*)&f_map}, {"_ZN3bmw3MapIjNS_7VariantEEixERKj", (void*)&f_at}, {"_ZN3bmw3MapIjNS_7VariantEE9removeAllEv", (void*)&f_clear},
        {"_ZN3bmw13DataTableBaseC1EPNS_3MapIjNS_7VariantEEEj", (void*)&f_table}, {"_ZTVN3bmw7Variant15ObjectContainerINS_11BasicStringItEEEE", (void*)vt_text},
        {"_ZNK3bmw6Parcel9readUInt8ERh", (void*)&f_u8}, {"_ZNK3bmw6Parcel9dataAvailEv", (void*)&f_avail},
        {"_ZTV21TextDatabaseSubsystem", (void*)vt_db}, {"_ZTV16CHmiTextDatabase", (void*)vt_tdb}, {"_ZN21TextDatabaseSubsystem11m_pInstanceE", (void*)&sub_ptr}};
    if (!strcmp__(n, "_ZN3bmw9PluginApp11updateModelEjRKNS_13DataTableBaseE")) return hide_list ? 0 : (void*)&f_list;
    if (!strcmp__(n, "_ZN3bmw9PluginApp17addHandlerWithMapEjjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE")) return hide_map ? 0 : (void*)&f_onmap;
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; ++i) if (!strcmp__(n, t[i].n)) return t[i].f;
    return 0;
}
static int deleted; static void f_del(void*) { ++deleted; } static void* fake_vt[4] = {0, (void*)&f_del, 0, 0};
namespace bmw {
template <> BasicString<char>::BasicString(const char*) : data(0) {}
template <> BasicString<char>::BasicString(const BasicString&) : data(0) {}
template <> BasicString<char>::~BasicString() {}
PluginApp::PluginApp(IDispatcher&, BasicString<char>, const Bundle&, const Bundle&) { *(void***)this = fake_vt; }
void PluginApp::addHandler(unsigned id, const Handler& h) { hs[nhs].id = id; hs[nhs].ev = 0; hs[nhs].map = 0; hs[nhs++].h = h; }
void PluginApp::addHandler(unsigned id, unsigned ev, const Handler& h) { hs[nhs].id = id; hs[nhs].ev = ev; hs[nhs].map = 0; hs[nhs++].h = h; }
void PluginApp::triggerEvent(unsigned e) { CHECK(!depth, "HmiMain под замком"); if (nev < 20) events[nev++] = e; }
}
static bmw::PluginApp* A;
static void fire(unsigned id, unsigned ev) { int hit = 0; for (int i = 0; i < nhs; ++i) if (hs[i].id == id && hs[i].ev == ev) { ++hit; if (hs[i].map) hs[i].k.stub(hs[i].k.object, *(const KeyMap*)8); else hs[i].h.stub(hs[i].h.object, *(const bmw::Parcel*)8); } CHECK(hit == 1, "обработчик %u/%u: %d", id, ev, hit); }
static void press(unsigned id) { parcel_n = 0; fire(id, 0); }
static void press_row(unsigned id, int r, int six = 0) { static unsigned char p[6]; memset(p, 0, 6); p[five(six)] = r; parcel = p; parcel_n = six ? 6 : 4; fire(id, 0); parcel_n = 0; }
static void open_page(unsigned id) { fire(id, 1); }
static void lang(int n) { db_obj[0] = (unsigned long)vt_tdb + 8; ((unsigned char*)db_obj)[4] = n; sub_obj[0] = (unsigned long)vt_db + 8; sub_obj[1] = (unsigned long)db_obj; sub_ptr = sub_obj; }

/* ---- машина ---- */
static Ecu* add(int a, unsigned diag, const char* var, int mode = 0, int latency = 90) { Ecu* e = &car[ncar++]; memset(e, 0, sizeof *e); e->addr = a; e->mode = mode; e->latency = latency; unsigned char* p = e->ident; p[0] = 0x5A; p[1] = 0x80; p[4] = 9; p[5] = 0x30; p[6] = 0x57; p[7] = 0x40; p[8] = 5; p[9] = 0x40; p[10] = diag >> 8; p[11] = diag; p[12] = var[0]; p[13] = var[1]; p[14] = 0x20; return e; }
static void fault(Ecu* e, unsigned code, int st) { unsigned char* p = e->faults + 3 * e->nf++; p[0] = code >> 8; p[1] = code; p[2] = st; }
static void e60() {   /* состав, близкий к машине: 05.2006, 530d, CIC High */
    ncar = 0; memset(&sim, 0, sizeof sim); sim.engine_testers = 3; sim.body_testers = 7; no_files = 0; hook = 0; part = 0;
    Ecu* e = add(0x12, 0x0011, "LS", E_PENDING); fault(e, 0x4560, 0x24); fault(e, 0x4252, 0xE8); fault(e, 0x4521, 0x10); fault(e, 0x4D01, 0x41);
    add(0x18, 0x0201, "XX"); e = add(0x29, 0x0BC3, "XX", E_BUSY, 350); fault(e, 0x5D90, 0x62); add(0x17, 0x0612, "XX"); add(0x00, 0x0BD0, "XX");
    e = add(0x40, 0x0690, "XX"); fault(e, 0xA0B5, 0x28); e = add(0x60, 0x06E0, "XX"); fault(e, 0xA3B1, 0x24); fault(e, 0x1234, 0x20);
    static const int rest[][2] = {{0x01, 0x0B20}, {0x02, 0x01C8}, {0x70, 0x0D60}, {0x72, 0x0730}, {0x78, 0x0791}, {0x64, 0x0421}, {0x65, 0x0710}, {0x67, 0x07F1}, {0x44, 0x0351}, {0x45, 0x0360}, {0x41, 0x06B0}, {0x6D, 0x0F19}, {0x6E, 0x0F19}, {0x62, 0x10E0}, {0x63, 0x10F0}, {0xA0, 0x1100}, {0x73, 0x0740}, {0x3D, 0x0680}, {0x37, 0x0670}, {0x36, 0x9999}};
    for (unsigned i = 0; i < sizeof rest / sizeof rest[0]; ++i) add(rest[i][0], rest[i][1], "XX", 0, 40 + rnd(120));
}
static void real_car() {   /* настоящие ответы: журнал первого чтения в машине */
    ncar = 0; memset(&sim, 0, sizeof sim); sim.body_testers = 1; no_files = 0; hook = 0; part = 0;
    for (unsigned i = 0; i < sizeof kReal / sizeof kReal[0]; ++i) { Ecu* e = &car[ncar++]; memset(e, 0, sizeof *e); e->addr = kReal[i].addr; e->latency = 60; memcpy(e->ident, kReal[i].ident, kReal[i].ni); e->ident[79] = kReal[i].ni; e->nf = kReal[i].faults[1]; memcpy(e->faults, kReal[i].faults + 2, kReal[i].nf - 2); }
}
static int has(int m, const char* s) { return strstr(shown[m], s) != 0; }
static int row_with(int m, const char* s) { for (int i = 0; i < nrows[m]; ++i) if (strstr(rows[m][i], s)) return i; return -1; }
static void dump(int m) { for (int i = 0; i < nrows[m]; ++i) out("      %s\n", rows[m][i]); }
static long scan() { long t = now_ms; press(ACTION_READ); CHECK(has(MODEL_READ, "Остановить") || has(MODEL_READ, "Stop"), "кнопка: %s", shown[MODEL_READ]); run_job(); CHECK(!conn, "соединение не закрыто"); CHECK(!bad_requests, "ЛИШНИЙ ЗАПРОС: %d", bad_requests); return now_ms - t; }

static void stop_hook() { press(ACTION_READ); }
static void browse_hook() { open_page(PAGE_MAIN); if (nrows[MODEL_UNITS] > 1) { press_row(ACTION_UNIT_ROW, 0); open_page(PAGE_UNIT); press_row(ACTION_FAULT_ROW, 0); open_page(PAGE_FAULT); press(ACTION_AGAIN); } }

extern "C" int main2(int, char**) {
    out("1. Запросы: пропускаются только два\n");
    { int ok = 0; unsigned char r[6]; for (int n = 1; n <= 6; ++n) for (int a = 0; a < 256; ++a) for (int b = 0; b < 256; ++b) { r[0] = a; r[1] = b; r[2] = r[3] = r[4] = r[5] = 0xFF; ok += dg_request_ok(r, n); } CHECK(ok == 2, "разрешено %d", ok);
      DgMoip m; m.s = 5; m.tester = 0xF7; unsigned char x[4] = {0x14, 0xFF, 0xFF, 0}, o[8]; m.model = 0xF7; CHECK(dg_ask(&m, 0xF7, 0x12, x, 3, o, 8, 10) == DG_REFUSED && !dg_send(&m, 0xF7, 0x12, x, 3) && !dg_send(&m, 0x63, 0x12, kDgIdent, 2), "14 прошёл"); }

    out("2. Загрузка и открытие страниц ничего не отправляют\n");
    e60(); lang(17);        /* русский в базе текстов HmiMain */
    A = (bmw::PluginApp*)pluginAppInfo.create(*(bmw::IDispatcher*)8, "DGPlugin", *(const bmw::Bundle*)8, *(const bmw::Bundle*)8);
    CHECK(A && nhs == 10, "обработчиков %d", nhs);
    open_page(PAGE_MAIN); open_page(PAGE_UNIT); open_page(PAGE_FAULT); press_row(ACTION_UNIT_ROW, 0); press_row(ACTION_FAULT_ROW, 0); press(ACTION_AGAIN); open_page(PAGE_MAIN_FIRST);
    CHECK(!opens && !threads && !nev, "соединений %d потоков %d переходов %d", opens, threads, nev);
    CHECK(has(MODEL_TITLE, "Диагностика") && has(MODEL_STATUS, "Ещё не читали") && has(MODEL_READ, "Прочитать"), "%s / %s", shown[MODEL_TITLE], shown[MODEL_STATUS]);
    CHECK(nrows[MODEL_UNITS] == 1 && strstr(rows[MODEL_UNITS][0], "появятся"), "%s", rows[MODEL_UNITS][0]);

    out("3. Полный опрос E60\n");
    { long t = scan(); out("   %s; опрос занял %d с (часы имитации)\n", shown[MODEL_STATUS], (int)(t / 1000)); dump(MODEL_UNITS); CHECK(t < 60000, "%d", (int)t); }
    CHECK(has(MODEL_STATUS, "Блоков: 27, ошибок: 7"), "%s", shown[MODEL_STATUS]);
    CHECK(!strcmp_(rows[MODEL_UNITS][0], "(3) DDE  Двигатель") && !strcmp_(rows[MODEL_UNITS][1], "(2) KOMBI  Приборная панель"), "%s", rows[MODEL_UNITS][0]);
    CHECK(in_log("no SGBD for address 36 diag 9999"), "журнал"); CHECK(dg_route == 0xF7, "%X", dg_route);
    press_row(ACTION_UNIT_ROW, 0); CHECK(nev == 1 && events[0] == EVENT_UNIT, "переход"); dump(MODEL_FAULTS);
    CHECK(has(MODEL_UNIT_TITLE, "DDE  Двигатель") && has(MODEL_UNIT_STATUS, "Ошибок: 3   D62M57B0"), "%s", shown[MODEL_UNIT_STATUS]);
    CHECK(nrows[MODEL_FAULTS] == 3 && row_with(MODEL_FAULTS, "4560  сохранена: Достоверность давления в рампе") == 0 && row_with(MODEL_FAULTS, "4252  сейчас") == 1 && row_with(MODEL_FAULTS, "4521") < 0, "строк %d", nrows[MODEL_FAULTS]);
    press_row(ACTION_FAULT_ROW, 1, 1); CHECK(nev == 2 && events[1] == EVENT_FAULT, "переход");
    out("   [%s] %s | %s | %s | %s\n", shown[MODEL_FAULT_TITLE], shown[MODEL_FAULT_TEXT], shown[MODEL_FAULT_STATE], shown[MODEL_FAULT_SIGN], shown[MODEL_FAULT_UNIT]);
    CHECK(has(MODEL_FAULT_TITLE, "DDE  4252") && has(MODEL_FAULT_TEXT, "Свеча накаливания цилиндра 5") && has(MODEL_FAULT_STATE, "присутствует сейчас, сохранена, с контрольной лампой") && has(MODEL_FAULT_SIGN, "недостоверный"), "страница ошибки");
    press_row(ACTION_FAULT_ROW, 2); CHECK(has(MODEL_FAULT_STATE, "ещё не сохранена") && has(MODEL_FAULT_SIGN, "выше порога"), "%s", shown[MODEL_FAULT_STATE]);
    press_row(ACTION_UNIT_ROW, 1); CHECK(row_with(MODEL_FAULTS, "1234  сохранена") == 1, "%s", rows[MODEL_FAULTS][1]); press_row(ACTION_FAULT_ROW, 1); CHECK(has(MODEL_FAULT_TEXT, "нет текста"), "%s", shown[MODEL_FAULT_TEXT]);

    out("4. Английский\n");
    lang(2); open_page(PAGE_MAIN); CHECK(!strcmp_(rows[MODEL_UNITS][0], "(3) DDE  Engine") && has(MODEL_STATUS, "Units: 27, faults: 7"), "%s", rows[MODEL_UNITS][0]);
    press_row(ACTION_UNIT_ROW, 0); press_row(ACTION_FAULT_ROW, 0); CHECK(has(MODEL_FAULT_TEXT, "Rail pressure plausibility") && has(MODEL_FAULT_STATE, "stored, not present now"), "%s", shown[MODEL_FAULT_TEXT]); lang(17); open_page(PAGE_MAIN);

    out("5. Кусочная передача, мусорные кадры, ошибки MOST от отсутствующих блоков\n");
    for (int i = 1; i <= 30; ++i) { e60(); rnd_s = i; sim.chunk = 1 + i % 9; sim.garbage = 1; sim.error_if_absent = i & 1; scan(); CHECK(has(MODEL_STATUS, "Блоков: 27, ошибок: 7"), "%d: %s", i, shown[MODEL_STATUS]); }

    out("6. Какой адрес тестера доходит до двигателя\n");
    e60(); sim.engine_testers = 2; sim.body_testers = 7; scan(); CHECK(dg_route == 0xFA && has(MODEL_STATUS, "Блоков: 27"), "%X %s", dg_route, shown[MODEL_STATUS]);
    e60(); sim.engine_testers = 0; scan(); CHECK(dg_route == 0xF7 && has(MODEL_STATUS, "Блоков: 23") && has(MODEL_HINT, "Блок двигателя не ответил"), "%X %s %s", dg_route, shown[MODEL_STATUS], shown[MODEL_HINT]);
    e60(); sim.engine_testers = 0; sim.body_testers = 4; scan(); CHECK(dg_route == 0xF4 && has(MODEL_STATUS, "Блоков: 23"), "%X %s", dg_route, shown[MODEL_STATUS]);
    e60(); sim.engine_testers = 8; sim.body_testers = 9; scan(); CHECK(dg_route == 0xF2 && has(MODEL_STATUS, "Блоков: 27"), "%X %s", dg_route, shown[MODEL_STATUS]);
    e60(); sim.engine_testers = 8; sim.body_testers = 9; sim.f2_deaf = 9; logn = 0; scan(); CHECK(dg_route == 0xF2 && in_log("route: tester F2 again 3, 12: ") && !in_log("route: tester F2 again 4"), "F2 с третьего раза: %X", dg_route);
    e60(); sim.engine_testers = 0; sim.body_testers = 1; logn = 0; { long t = scan(); CHECK(dg_route == 0xF7 && in_log("route: tester F2 again 4, 12: 0, 18: 0, 29: 0, 17: 0") && t < 90000, "F2 молчит: %X %d", dg_route, (int)t); }
    e60(); sim.engine_testers = 16; sim.body_testers = 31; scan(); CHECK(dg_route == 0xF1 && has(MODEL_STATUS, "Блоков: 27"), "%X %s", dg_route, shown[MODEL_STATUS]);
    out("   блоки MOST через их собственную модель\n");
    e60(); { static const int m[] = {0x62, 0x63, 0xA0, 0x37, 0x36}; for (int i = 0; i < 5; ++i) ecu_at(m[i])->mode = E_MOST; fault(ecu_at(0x63), 0xC57F, 0x64); logn = 0; } { long t = scan(); CHECK(has(MODEL_STATUS, "Блоков: 27, ошибок: 8") && in_log("ident by model 63"), "%s", shown[MODEL_STATUS]); out("   %s, %d с\n", shown[MODEL_STATUS], (int)(t / 1000)); }
    { int r = row_with(MODEL_UNITS, "(1) CIC  "); CHECK(r >= 0, "CIC"); press_row(ACTION_UNIT_ROW, r); CHECK(has(MODEL_UNIT_STATUS, "Ошибок: 1"), "%s", shown[MODEL_UNIT_STATUS]); ecu_at(0x63)->nf = 0; press(ACTION_AGAIN); run_job(); CHECK(has(MODEL_UNIT_STATUS, "Ошибок: 0") && !bad_requests, "%s", shown[MODEL_UNIT_STATUS]); }

    out("7. Отказы\n");
    e60(); sim.refuse = 1; scan(); CHECK(has(MODEL_STATUS, "Служба диагностики CIC недоступна") && nrows[MODEL_UNITS] == 1, "%s", shown[MODEL_STATUS]);
    e60(); sim.net_off = 1; scan(); CHECK(has(MODEL_STATUS, "включите зажигание"), "%s", shown[MODEL_STATUS]);
    e60(); sim.no_registry = 1; scan(); CHECK(has(MODEL_STATUS, "недоступна"), "%s", shown[MODEL_STATUS]);
    e60(); sim.engine_testers = sim.body_testers = 0; { long t = scan(); CHECK(has(MODEL_STATUS, "Ни один блок не ответил") && t < 40000, "%s %d", shown[MODEL_STATUS], (int)t); }
    e60(); no_thread = 1; press(ACTION_READ); no_thread = 0; CHECK(has(MODEL_STATUS, "Не удалось") && g_job == JOB_NONE, "%s", shown[MODEL_STATUS]);
    e60(); no_files = 1; scan(); CHECK(has(MODEL_STATUS, "Блоков: 27, ошибок: 7"), "%s", shown[MODEL_STATUS]); press_row(ACTION_UNIT_ROW, 0); CHECK(!strcmp_(rows[MODEL_FAULTS][0], "4560  сохранена"), "%s", rows[MODEL_FAULTS][0]);

    out("8. Обрывы связи\n");
    e60(); sim.drop_after = 7; sim.drops = 2; scan(); CHECK(has(MODEL_STATUS, "Блоков: 27, ошибок: 7") && !has(MODEL_STATUS, "прервалась"), "%s", shown[MODEL_STATUS]);
    e60(); sim.drop_after = 9; sim.drops = 99; scan(); CHECK(has(MODEL_STATUS, "Связь прервалась. Блоков: "), "%s", shown[MODEL_STATUS]); out("   %s\n", shown[MODEL_STATUS]);
    e60(); sim.drop_after = 1; sim.drops = 99; scan(); CHECK(has(MODEL_STATUS, "прервалась") && nrows[MODEL_UNITS] == 1, "%s", shown[MODEL_STATUS]);

    out("9. Остановка и листание страниц во время опроса\n");
    for (int i = 0; i < 40; ++i) { e60(); hook = stop_hook; hook_at = now_ms + 100 + i * 700; long at = hook_at; press(ACTION_READ); run_job(); if (!hook) CHECK(now_ms - at < 400, "остановка через %d мс", (int)(now_ms - at)); CHECK(!conn && g_job == JOB_NONE && has(MODEL_READ, "Прочитать"), "%s", shown[MODEL_READ]); hook = 0; }
    e60(); hook = stop_hook; hook_at = now_ms + 18000; press(ACTION_READ); run_job(); CHECK(has(MODEL_STATUS, "Остановлено. Блоков: "), "%s", shown[MODEL_STATUS]); out("   %s\n", shown[MODEL_STATUS]);
    for (int i = 0; i < 25; ++i) { e60(); hook = browse_hook; hook_at = now_ms + 500 + i * 900; scan(); CHECK(has(MODEL_STATUS, "Блоков: 27, ошибок: 7"), "%s", shown[MODEL_STATUS]); }

    out("10. Блоки, которые отвечают не по правилам\n");
    e60(); ecu_at(0x40)->mode = E_NRC; ecu_at(0x60)->mode = E_SILENT18; ecu_at(0x18)->mode = E_LATE; ecu_at(0x17)->mode = E_ODD_IDENT; scan(); out("   %s\n", shown[MODEL_STATUS]);
    CHECK(has(MODEL_STATUS, "Блоков: 27, ошибок: 4, не прочитано: 3"), "%s", shown[MODEL_STATUS]); { int r = row_with(MODEL_UNITS, "(?) CAS"); CHECK(r == 3, "%d", r); press_row(ACTION_UNIT_ROW, r); CHECK(has(MODEL_UNIT_STATUS, "не отдал"), "%s", shown[MODEL_UNIT_STATUS]); int e = nev; press_row(ACTION_FAULT_ROW, 0); CHECK(nev == e, "переход с пустой строки"); }

    out("11. «Прочитать ещё раз»\n");
    ecu_at(0x40)->mode = 0; press(ACTION_AGAIN); CHECK(has(MODEL_AGAIN, "Читаю"), "%s", shown[MODEL_AGAIN]); press(ACTION_READ); run_job(); CHECK(has(MODEL_UNIT_STATUS, "Ошибок: 1   CAS") && has(MODEL_AGAIN, "ещё раз") && has(MODEL_STATUS, "ошибок: 5, не прочитано: 2"), "%s / %s", shown[MODEL_UNIT_STATUS], shown[MODEL_STATUS]);
    ecu_at(0x40)->nf = 0; press_row(ACTION_FAULT_ROW, 0); press(ACTION_AGAIN); run_job(); CHECK(has(MODEL_UNIT_STATUS, "Ошибок: 0") && !strcmp_(rows[MODEL_FAULTS][0], "Ошибок нет") && has(MODEL_FAULT_TEXT, "Ошибок нет"), "%s", rows[MODEL_FAULTS][0]);
    sim.refuse = 1; press(ACTION_AGAIN); run_job(); CHECK(has(MODEL_UNIT_STATUS, "не отдал"), "%s", shown[MODEL_UNIT_STATUS]); CHECK(!bad_requests, "лишние запросы");

    out("12. Длинные списки\n");
    e60(); ncar = 0; for (int i = 0; i < DG_ASKED; ++i) add(kDgUnits[i].addr, 0x7777, "XX", 0, 20); { Ecu* e = ecu_at(0x12); for (int i = 0; i < 130; ++i) fault(e, 0x4000 + i, 0x20); }
    scan(); CHECK(nrows[MODEL_UNITS] == 31 && row_with(MODEL_UNITS, "Дальше") == 30 && has(MODEL_STATUS, "Блоков: 54, ошибок: 120") && !strcmp_(rows[MODEL_UNITS][0], "(120+) DDE  Двигатель"), "%d %s %s", nrows[MODEL_UNITS], shown[MODEL_STATUS], rows[MODEL_UNITS][0]);
    { int e = nev; press_row(ACTION_UNIT_ROW, 30); CHECK(nev == e && nrows[MODEL_UNITS] == 25 && row_with(MODEL_UNITS, "Назад") == 0, "%d", nrows[MODEL_UNITS]); press_row(ACTION_UNIT_ROW, 0); CHECK(nrows[MODEL_UNITS] == 31, "%d", nrows[MODEL_UNITS]); press_row(ACTION_UNIT_ROW, 200); CHECK(nev == e, "строка 200"); }
    press_row(ACTION_UNIT_ROW, 0); for (int i = 0; i < 3; ++i) press_row(ACTION_FAULT_ROW, i ? 31 : 30); CHECK(nrows[MODEL_FAULTS] == 31 && row_with(MODEL_FAULTS, "4077") == 30, "%d %s", nrows[MODEL_FAULTS], rows[MODEL_FAULTS][30]);

    out("13. Случайные байты вместо ответов (4000 опросов одного кадра)\n");
    for (int i = 0; i < 4000; ++i) {
        rnd_s = i * 7 + 1; DgMoip m; m.s = -1; via = 0xF7; memset(&sim, 0, sizeof sim); part = 0; dg_cancel = 0; ncar = 0; add(0x40, 0x0690, "XX", 0, 5); sim.body_testers = 7; sim.chunk = 1 + rnd(40);
        if (dg_open(&m, 0xF7, 10000)) { CHECK(0, "open"); continue; }
        unsigned char g[200]; unsigned n = 1 + rnd(200); for (unsigned k = 0; k < n; ++k) g[k] = rnd(3) ? rnd(256) : rnd(16);
        if (rnd(2)) { static const unsigned char h[] = {0, 0, 2, 0xDB, 0, 0, 6, 0xF7, 0, 0x50, 0x0C, 0, 0x40, 0xF7, 0x58}; memcpy(g, h, 15 < n ? 15 : n); if (n > 1) { g[0] = 0; g[1] = rnd(4) ? n : rnd(256); } }
        push(now_ms + 1, g, n); long t = now_ms; unsigned char o[64]; memset(o, 0x77, 64); int r = dg_ask(&m, 0xF7, 0x40, kDgFaults, 4, o, 40, 3000); CHECK(r <= 40 && r >= DG_REFUSED && now_ms - t <= 16000 && o[40] == 0x77, "r %d за %d", r, (int)(now_ms - t));
        DgUnit u; u.texts = 0; u.name = 5; if (r > 0) { dg_parse_faults(&u, o, r); CHECK(u.n <= 13, "%d", u.n); } dg_close(&m);
    }

    out("15. Ответы настоящей машины (первое чтение, 23.12.2026)\n");
    if (sizeof kReal / sizeof kReal[0] > 1) {
        logn = 0; real_car(); long t = scan(); out("   %s | %s | %d с\n", shown[MODEL_STATUS], shown[MODEL_HINT], (int)(t / 1000)); for (int i = 0; i < nrows[MODEL_UNITS]; ++i) if (rows[MODEL_UNITS][i][1] != '0') out("      %s\n", rows[MODEL_UNITS][i]);
        CHECK(has(MODEL_STATUS, "Блоков: 17, ошибок: 12") && has(MODEL_HINT, "Блок двигателя не ответил") && !in_log("no SGBD"), "%s", shown[MODEL_STATUS]);
        for (int i = 0; i < 7; ++i) { press_row(ACTION_UNIT_ROW, i); for (int k = 0; k < nrows[MODEL_FAULTS]; ++k) { out("        %s\n", rows[MODEL_FAULTS][k]); CHECK(strstr(rows[MODEL_FAULTS][k], ": "), "без текста"); } }
    }
    out("14. Старая сборка без addHandlerWithMap и списков; выгрузка\n");
    e60(); scan(); CHECK(has(MODEL_STATUS, "Блоков: 27"), "%s", shown[MODEL_STATUS]);
    press(ACTION_READ); hook = 0; { void* (*f)(void*) = job_fn; job_fn = 0; (void)f; long t = now_ms; pluginAppInfo.destroy(A); CHECK(deleted == 1 && now_ms - t <= 1100, "выгрузка %d мс", (int)(now_ms - t)); int m = nrows[MODEL_UNITS]; strcpy_(shown[MODEL_STATUS], "-"); f(0); CHECK(!strcmp_(shown[MODEL_STATUS], "-") && nrows[MODEL_UNITS] == m, "отправка после выгрузки"); }
    logn = 0; nhs = 0; hide_map = hide_list = 1; memset(&hmi, 0, sizeof hmi); A = (bmw::PluginApp*)pluginAppInfo.create(*(bmw::IDispatcher*)8, "DGPlugin", *(const bmw::Bundle*)8, *(const bmw::Bundle*)8); CHECK(nhs == 10 && !hs[9].map, "%d", nhs); e60(); open_page(PAGE_MAIN); scan(); CHECK(has(MODEL_STATUS, "Блоков: 27") && in_log("some functions are missing"), "%s", shown[MODEL_STATUS]);
    dg_result_clear(&g_shown); dg_result_clear(&g_read); CHECK(live == 0, "не освобождено: %d", live);
    CHECK(!bad_requests, "лишние запросы: %d", bad_requests);
    out("Проверок %d, ошибок %d\n", checks, fails);
    return fails != 0;
}
