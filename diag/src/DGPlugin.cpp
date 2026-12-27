/* DGPlugin: "Diagnostics" in the CIC's Vehicle information menu. Reads the fault memories of the car's control units
 * and shows them: units with their number of faults, a unit's faults, one fault. BMW CIC HIGH, QNX 6.3.2, SH4.
 *
 * READS ONLY, and only when its button is pressed: nothing is sent to the car at start, when a page opens or in the
 * background. The two requests it can make are in dg_moip.h (dg_request_ok); clearing faults, coding and controlling
 * outputs do not exist here.
 *
 * A plugin of its own, next to CarPlay's (cpl/): own folders, own pages, no hook in HmiMain, nothing shared with it.
 * The glue to HmiMain (PluginApp, text and list models, language) follows cpl/src/plugin/CPPlugin.cpp.
 *
 * Threads: HmiMain's thread calls the handlers; reading runs on a worker of its own, one at a time, which hands over a
 * finished result under dg_mtx and then sends the page's models itself (as CarPlay's threads send its status line).
 * dg_mtx is never held while HmiMain is called. */
#include "dg_version.h"

namespace bmw {
class IDispatcher;
class Bundle;
class Parcel;
class Variant { public: unsigned int type() const; };
template <class K, class V> class Map {};
template <class T> class BasicString {
public:
    explicit BasicString(const T*);
    BasicString(const BasicString&);
    ~BasicString();
private:
    T* data;
};
/* operator() == stub(object, argument); object != 0 (as in CPPlugin.cpp) */
template <class R, class A1, class A2, class A3, class A4> class Delegate {
public:
    void* object;
    R (*stub)(void*, A1);
};
class PluginApp {
public:
    PluginApp(IDispatcher&, BasicString<char>, const Bundle& dependencies, const Bundle& parameters);
    void addHandler(unsigned, const Delegate<bool, const Parcel&, void, void, void>&);
    void addHandler(unsigned, unsigned, const Delegate<bool, const Parcel&, void, void, void>&);
    void triggerEvent(unsigned);
private:
    unsigned int reserved[128];   /* larger than the CIC's own (>= 268 bytes) */
};
}

static volatile int dg_cancel = 0;   /* a running job ends within 100 ms */
#ifdef DG_TEST
#include "dg_test_os.h"
#else
#include "dg_sock.h"
#include <dlfcn.h>
#include <pthread.h>
#endif
#define CPL_I18N_SHIM_ONLY
#include "../../cpl/src/cic/cpl_i18n.h"    /* the CIC's language numbers */
#include "dg_moip.h"
#include "dg_core.h"

typedef char pointer_must_be_32_bits[sizeof(void*) == 4 ? 1 : -1];
typedef bmw::Delegate<bool, const bmw::Parcel&, void, void, void> Handler;
typedef bmw::Map<unsigned int, bmw::Variant> KeyMap;
typedef bmw::Delegate<bool, const KeyMap&, void, void, void> KeyHandler;
typedef char delegate_must_be_two_words[sizeof(Handler) == 8 ? 1 : -1];

namespace {

/* IDs must match DGPlugin.xml. */
enum {
    ACTION_READ = 301, ACTION_UNIT_ROW = 302, ACTION_AGAIN = 303, ACTION_FAULT_ROW = 304,
    EVENT_UNIT = 401, EVENT_FAULT = 402,
    PAGE_MAIN = 20, PAGE_MAIN_FIRST = 21, PAGE_UNIT = 30, PAGE_UNIT_FIRST = 31, PAGE_FAULT = 40, PAGE_FAULT_FIRST = 41,
    MODEL_TITLE = 200, MODEL_READ = 201, MODEL_STATUS = 202, MODEL_HINT = 203, MODEL_UNITS = 210,
    MODEL_UNIT_TITLE = 220, MODEL_UNIT_STATUS = 221, MODEL_AGAIN = 222, MODEL_FAULTS = 223,
    MODEL_FAULT_TITLE = 230, MODEL_FAULT_TEXT = 231, MODEL_FAULT_STATE = 232, MODEL_FAULT_SIGN = 233, MODEL_FAULT_UNIT = 234,
    EVENT_FOCUS = 1
};
enum { ROWS = 30, ROW_TEXT = 220, LINE = 360 };   /* rows of a list at a time, besides "previous" and "next" */

/* ---- texts ---- */
struct Text { const char* en; const char* ru; };
static const Text
    T_TITLE = {"Diagnostics", "Диагностика"},
    T_READ = {"Read faults", "Прочитать ошибки"},
    T_STOP = {"Stop", "Остановить"},
    T_STOPPING = {"Stopping...", "Останавливаю..."},
    T_HINT = {"Only with the car standing and the ignition on", "Только на стоящей машине с включённым зажиганием"},
    T_IDLE = {"Not read yet", "Ещё не читали"},
    T_CONNECTING = {"Connecting to the car...", "Подключаюсь к блокам..."},
    T_READING = {"Reading ", "Читаю "},
    T_OF = {" of ", " из "},
    T_FOUND = {"Units: ", "Блоков: "},
    T_FAULTS = {", faults: ", ", ошибок: "},
    T_UNREAD = {", not read: ", ", не прочитано: "},
    T_PART = {"Stopped. ", "Остановлено. "},
    T_BROKEN = {"Connection lost. ", "Связь прервалась. "},
    T_NO_ENGINE = {"The engine unit did not answer: is the ignition on?", "Блок двигателя не ответил: включено ли зажигание?"},
    T_NO_SERVICE = {"The CIC's diagnosis service is not available", "Служба диагностики CIC недоступна"},
    T_NET_OFF = {"The car's network is off: switch the ignition on", "Сеть машины спит: включите зажигание"},
    T_NO_ANSWER = {"No control unit answered. Switch the ignition on", "Ни один блок не ответил. Включите зажигание"},
    T_LOST = {"The connection to the diagnosis service was lost", "Связь со службой диагностики прервалась"},
    T_NO_THREAD = {"Could not start reading", "Не удалось начать чтение"},
    T_STOPPED = {"Stopped, nothing was read", "Остановлено, ничего не прочитано"},
    T_LIST_EMPTY = {"The control units appear here", "Здесь появятся блоки"},
    T_PREV = {"<< Previous", "<< Назад по списку"},
    T_NEXT = {"More >>", "Дальше >>"},
    T_AGAIN = {"Read again", "Прочитать ещё раз"},
    T_AGAIN_BUSY = {"Reading...", "Читаю..."},
    T_NONE = {"No faults", "Ошибок нет"},
    T_NOT_READ = {"The unit did not give its fault memory", "Блок не отдал память ошибок"},
    T_UNIT_FAULTS = {"Faults: ", "Ошибок: "},
    T_NOW = {"now", "сейчас"},
    T_STORED = {"stored", "сохранена"},
    T_STATE = {"State: ", "Состояние: "},
    T_ST_NOW_STORED = {"present now, stored", "присутствует сейчас, сохранена"},
    T_ST_NOW = {"present now, not stored yet", "присутствует сейчас, ещё не сохранена"},
    T_ST_STORED = {"stored, not present now", "сохранена, сейчас не присутствует"},
    T_LAMP = {", warning lamp", ", с контрольной лампой"},
    T_SIGN = {"Sign: ", "Признак: "},
    T_SIGN_NONE = {"not given", "не указан"},
    T_SIGN_HIGH = {"signal above the limit", "сигнал выше порога"},
    T_SIGN_LOW = {"signal below the limit", "сигнал ниже порога"},
    T_SIGN_LOST = {"no signal", "нет сигнала"},
    T_SIGN_ODD = {"implausible signal", "недостоверный сигнал"},
    T_NO_TEXT = {"No text for this code", "Для этого кода нет текста"},
    T_UNIT = {"Unit: ", "Блок: "};

static volatile int g_ru = 0;
static const char* tr(const Text& t) { return g_ru ? t.ru : t.en; }
static const char* unit_name(int i) { return g_ru ? kDgUnits[i].ru : kDgUnits[i].en; }

/* ---- HmiMain: found by name, as CPPlugin.cpp does ---- */
typedef void (*WideCtor)(void* self, const unsigned short* text);
typedef void (*Dtor)(void* self);
typedef void (*WideUpdate)(bmw::PluginApp* app, unsigned model, const void* text);
typedef void (*MapCtor)(void* self, int buckets);
typedef void** (*MapAt)(void* self, const unsigned* key);
typedef void (*TableCtor)(void* self, void* map, unsigned columns);
typedef bool (*ParcelReadU8)(const bmw::Parcel*, unsigned char&);
typedef unsigned (*ParcelAvail)(const bmw::Parcel*);
typedef void (*AddMapSub)(bmw::PluginApp*, unsigned, unsigned, const KeyHandler&);
/* Two senders, HmiMain's thread and the worker, each with maps of its own: of a sender's two maps the one sent last is
 * left alone until the next has been sent. */
enum { FROM_HMI, FROM_WORKER, SENDERS };
static struct {
    WideCtor wide; Dtor wide_end; WideUpdate text;
    MapCtor map; MapAt at; Dtor clear; TableCtor table; WideUpdate list;
    const unsigned long* text_vt;
    ParcelReadU8 u8; ParcelAvail avail; AddMapSub on_map;
    unsigned long* const* textdb;
    unsigned long textdb_vptr[3];
    int texts_ok, lists_ok;
} hmi;
static unsigned long g_maps[SENDERS][2][16], g_tables[SENDERS][2][8];   /* 24 and 14 bytes on the CIC: the rest is margin */
static int g_map_made[SENDERS][2], g_map_last[SENDERS];
static bmw::PluginApp* volatile g_app = 0;

static void hmi_find(void) {
    void* h = dlopen(0, RTLD_NOW);
    if (!h) return;
    hmi.wide = (WideCtor)dlsym(h, "_ZN3bmw11BasicStringItEC1EPKt");
    hmi.wide_end = (Dtor)dlsym(h, "_ZN3bmw11BasicStringItED1Ev");
    hmi.text = (WideUpdate)dlsym(h, "_ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringItEE");
    hmi.map = (MapCtor)dlsym(h, "_ZN3bmw3MapIjNS_7VariantEEC1Ei");
    hmi.at = (MapAt)dlsym(h, "_ZN3bmw3MapIjNS_7VariantEEixERKj");
    hmi.clear = (Dtor)dlsym(h, "_ZN3bmw3MapIjNS_7VariantEE9removeAllEv");
    hmi.table = (TableCtor)dlsym(h, "_ZN3bmw13DataTableBaseC1EPNS_3MapIjNS_7VariantEEEj");
    if (!hmi.table) hmi.table = (TableCtor)dlsym(h, "_ZN3bmw13DataTableBaseC2EPNS_3MapIjNS_7VariantEEEj");
    hmi.list = (WideUpdate)dlsym(h, "_ZN3bmw9PluginApp11updateModelEjRKNS_13DataTableBaseE");
    hmi.text_vt = (const unsigned long*)dlsym(h, "_ZTVN3bmw7Variant15ObjectContainerINS_11BasicStringItEEEE");
    hmi.u8 = (ParcelReadU8)dlsym(h, "_ZNK3bmw6Parcel9readUInt8ERh");
    hmi.avail = (ParcelAvail)dlsym(h, "_ZNK3bmw6Parcel9dataAvailEv");
    hmi.on_map = (AddMapSub)dlsym(h, "_ZN3bmw9PluginApp17addHandlerWithMapEjjRKNS_8DelegateIbRKNS_3MapIjNS_7VariantEEEvvvEE");
    hmi.texts_ok = hmi.wide && hmi.wide_end && hmi.text;
    hmi.lists_ok = hmi.texts_ok && hmi.map && hmi.at && hmi.clear && hmi.table && hmi.list && hmi.text_vt;
    /* the language of HmiMain's own menus: its text database object */
    unsigned long v0 = (unsigned long)dlsym(h, "_ZTV21TextDatabaseSubsystem");
    unsigned long v1 = (unsigned long)dlsym(h, "_ZTV16CHmiTextDatabase"), v2 = (unsigned long)dlsym(h, "_ZTV19CHmiZipTextDatabase");
    if (v0 && (v1 || v2)) {
        hmi.textdb_vptr[0] = v0 + 8; hmi.textdb_vptr[1] = v1 ? v1 + 8 : 0; hmi.textdb_vptr[2] = v2 ? v2 + 8 : 0;
        hmi.textdb = (unsigned long* const*)dlsym(h, "_ZN21TextDatabaseSubsystem11m_pInstanceE");
    }
}
/* Russian if HmiMain's menus are, else English. Stays as it is while the database is not there. */
static void language_read(void) {
    const unsigned long* s = hmi.textdb ? *(unsigned long* const volatile*)hmi.textdb : 0;
    if (!s || ((unsigned long)s & 3) || s[0] != hmi.textdb_vptr[0]) return;
    const unsigned long* db = (const unsigned long*)s[1];
    if (!db || ((unsigned long)db & 3)) return;
    int zip = hmi.textdb_vptr[2] && db[0] == hmi.textdb_vptr[2];
    if (!zip && !(hmi.textdb_vptr[1] && db[0] == hmi.textdb_vptr[1])) return;
    int n = cpl_lang_from_textdb(*((const volatile unsigned char*)db + 4), zip);
    if (n) g_ru = cpl_lang_from_cic(n) == CPL_LANG_RU;
}
/* UTF-8 -> UTF-16, for texts within the BMP; a byte that starts no whole sequence is taken as Latin-1. */
static void widen(const char* text, unsigned short* out, unsigned cap) {
    const unsigned char* s = (const unsigned char*)text;
    unsigned n = 0;
    while (*s && n + 1 < cap) {
        unsigned c = *s++, tail = (c & 0xE0u) == 0xC0u ? 1 : (c & 0xF0u) == 0xE0u ? 2 : 0;
        unsigned v = c & (0x3Fu >> tail), k = 0;
        while (k < tail && (s[k] & 0xC0u) == 0x80u) v = (v << 6) | (s[k++] & 0x3Fu);
        if (tail && k == tail) { c = v; s += tail; }
        out[n++] = (unsigned short)c;
    }
    out[n] = 0;
}
static void send_text(unsigned model, const char* text) {
    unsigned short w[LINE];
    union { void* p; unsigned long margin[4]; } str;
    bmw::PluginApp* app = g_app;
    if (!app || !hmi.texts_ok) return;
    widen(*text ? text : " ", w, LINE);
    hmi.wide(&str, w);
    hmi.text(app, model, &str);
    hmi.wide_end(&str);
}
static void send_text(unsigned model, const Text& t) { send_text(model, tr(t)); }
struct Rows { int n; char t[ROWS + 2][ROW_TEXT]; };
static void send_rows(int from, unsigned model, const Rows& rows) {
    bmw::PluginApp* app = g_app;
    if (!app || !hmi.lists_ok || rows.n < 1) return;
    int b = !g_map_last[from];
    void* map = g_maps[from][b];
    if (!g_map_made[from][b]) { hmi.map(map, 10); g_map_made[from][b] = 1; }
    else hmi.clear(map);
    for (int r = 0; r < rows.n; ++r) {
        unsigned short w[ROW_TEXT];
        unsigned key = (unsigned)r;
        unsigned long* cell = static_cast<unsigned long*>(::operator new(2 * sizeof(unsigned long)));   /* the map frees it */
        if (!cell) return;
        widen(rows.t[r], w, ROW_TEXT);
        cell[0] = (unsigned long)(hmi.text_vt + 2);
        hmi.wide(&cell[1], w);
        *hmi.at(map, &key) = cell;
    }
    hmi.table(g_tables[from][b], map, 1);
    hmi.list(app, model, g_tables[from][b]);
    g_map_last[from] = b;
}

/* ---- what is shown ---- */
static pthread_mutex_t dg_mtx = PTHREAD_MUTEX_INITIALIZER;   /* g_shown, g_order and the texts in them */
struct Lock { Lock() { pthread_mutex_lock(&dg_mtx); } ~Lock() { pthread_mutex_unlock(&dg_mtx); } };
static DgResult g_shown, g_read;       /* on the pages; what the worker is filling */
static DgUnit g_one;                   /* the worker's, "Read again" */
static unsigned char g_order[DG_UNITS];   /* g_shown's units as listed */
enum { JOB_NONE, JOB_SCAN, JOB_ONE };
static volatile int g_job = JOB_NONE;     /* set by HmiMain's thread, back to JOB_NONE by the worker as its last step */
static volatile int g_end = 1;            /* how the last scan ended: DG_* or 0; 1 none yet */
static volatile int g_engine = 1;
static volatile int g_from_unit = 0, g_from_fault = 0;   /* the first row shown of each list */
static volatile int g_unit = -1;          /* the unit's page: index in kDgUnits */
static volatile int g_fault = -1;         /* the fault's page: its code */

static int sum_faults(const DgResult& r) { int n = 0; for (int i = 0; i < r.n; ++i) n += r.u[i].n; return n; }
static int sum_unread(const DgResult& r) { int n = 0; for (int i = 0; i < r.n; ++i) n += r.u[i].read != DG_READ_OK; return n; }
/* Most faults first, then units that gave no fault memory, then the clean ones; alike ones in the order they were asked. */
static int rank(const DgUnit& u) { return u.n ? 1000 + u.n : u.read != DG_READ_OK ? 1 : 0; }
static void order_units() {
    for (int i = 0; i < g_shown.n; ++i) {
        int k = i;
        while (k > 0 && rank(g_shown.u[g_order[k - 1]]) < rank(g_shown.u[i])) { g_order[k] = g_order[k - 1]; --k; }
        g_order[k] = (unsigned char)i;
    }
}
static DgUnit* unit_shown() { for (int i = 0; i < g_shown.n; ++i) if (g_shown.u[i].name == g_unit) return &g_shown.u[i]; return 0; }

static unsigned put(char* b, unsigned n, const Text& t) { return dg_put(b, n, LINE, tr(t)); }
static unsigned put(char* b, unsigned n, const char* t) { return dg_put(b, n, LINE, t); }
static unsigned put(char* b, unsigned n, int v) { return dg_put_int(b, n, LINE, v); }

static void status_line(char* b) {
    unsigned n = 0;
    b[0] = 0;
    if (g_job == JOB_SCAN) {
        int i = dg_progress.unit;
        if (i < 0) { put(b, 0, T_CONNECTING); return; }
        n = put(b, n, T_READING); n = put(b, n, dg_progress.step); n = put(b, n, T_OF); n = put(b, n, dg_progress.all);
        n = put(b, n, ": "); n = put(b, n, kDgUnits[i].tag);
        n = put(b, n, T_FAULTS); put(b, n, dg_progress.faults);
        return;
    }
    int end = g_end, units, faults, unread;
    { Lock l; units = g_shown.n; faults = sum_faults(g_shown); unread = sum_unread(g_shown); }
    if (end == 1) { put(b, 0, T_IDLE); return; }
    if (end == DG_CANCELLED && !units) { put(b, 0, T_STOPPED); return; }
    if (end && !units) {
        put(b, 0, end == DG_NO_SERVICE ? T_NO_SERVICE : end == DG_NET_OFF ? T_NET_OFF : end == DG_LOST ? T_LOST
                  : end == DG_NO_REGISTRY ? T_NO_SERVICE : T_NO_ANSWER);
        return;
    }
    if (end == DG_CANCELLED) n = put(b, n, T_PART);
    else if (end) n = put(b, n, T_BROKEN);
    n = put(b, n, T_FOUND); n = put(b, n, units); n = put(b, n, T_FAULTS); n = put(b, n, faults);
    if (unread) { n = put(b, n, T_UNREAD); put(b, n, unread); }
}
static void main_status() {
    char b[LINE];
    status_line(b);
    send_text(MODEL_STATUS, b);
    send_text(MODEL_READ, g_job != JOB_SCAN ? T_READ : dg_cancel ? T_STOPPING : T_STOP);
    send_text(MODEL_HINT, g_job == JOB_NONE && !g_end && !g_engine ? T_NO_ENGINE : T_HINT);
}
static Rows g_rows[SENDERS];
/* Rows [from, from + ROWS) of all, with "previous" and "next" where there are more. */
struct Window { int from, to, prev, next; };
static Window window(int from, int all) {
    Window w;
    w.from = from < all ? from : 0;
    w.to = w.from + ROWS < all ? w.from + ROWS : all;
    w.prev = w.from > 0; w.next = w.to < all;
    return w;
}
static char* row(Rows& r) { char* t = r.t[r.n++]; t[0] = 0; return t; }
static unsigned rput(char* t, unsigned n, const char* s) { return dg_put(t, n, ROW_TEXT, s); }
static void main_list(int from) {
    Rows& r = g_rows[from];
    r.n = 0;
    {
        Lock l;
        Window w = window(g_from_unit, g_shown.n);
        if (w.prev) rput(row(r), 0, tr(T_PREV));
        for (int i = w.from; i < w.to; ++i) {
            const DgUnit& u = g_shown.u[g_order[i]];
            char* t = row(r);
            unsigned n = rput(t, 0, "(");
            if (u.read != DG_READ_OK) n = rput(t, n, "?");
            else { n = dg_put_int(t, n, ROW_TEXT, u.n); if (u.more) n = rput(t, n, "+"); }
            n = rput(t, n, ") "); n = rput(t, n, kDgUnits[u.name].tag); n = rput(t, n, "  "); rput(t, n, unit_name(u.name));
        }
        if (w.next) rput(row(r), 0, tr(T_NEXT));
        if (!r.n) rput(row(r), 0, tr(T_LIST_EMPTY));
    }
    send_rows(from, MODEL_UNITS, r);
}
static void main_page(int from) { send_text(MODEL_TITLE, T_TITLE); main_status(); main_list(from); }

static void unit_page(int from) {
    Rows& r = g_rows[from];
    char title[LINE], line[LINE];
    int i = g_unit;
    if (i < 0) return;
    unsigned n = put(title, 0, kDgUnits[i].tag); n = put(title, n, "  "); put(title, n, unit_name(i));
    r.n = 0; line[0] = 0;
    {
        Lock l;
        const DgUnit* u = unit_shown();
        if (!u || u->read != DG_READ_OK) { put(line, 0, T_NOT_READ); rput(row(r), 0, " "); }
        else {
            n = put(line, 0, T_UNIT_FAULTS); n = put(line, n, u->n); if (u->more) n = put(line, n, "+");
            if (u->sgbd[0]) { n = put(line, n, "   "); put(line, n, u->sgbd); }
            Window w = window(g_from_fault, u->n);
            if (w.prev) rput(row(r), 0, tr(T_PREV));
            for (int k = w.from; k < w.to; ++k) {
                const DgFault& f = u->f[k];
                char* t = row(r);
                unsigned m = dg_put_hex(t, 0, ROW_TEXT, f.code, 4);
                m = rput(t, m, "  "); m = rput(t, m, tr(f.status & DG_ST_NOW ? T_NOW : T_STORED));
                const char* x = dg_fault_text(u, &f, g_ru);
                if (*x) { m = rput(t, m, ": "); rput(t, m, x); }
            }
            if (w.next) rput(row(r), 0, tr(T_NEXT));
            if (!r.n) rput(row(r), 0, tr(T_NONE));
        }
    }
    send_text(MODEL_UNIT_TITLE, title);
    send_text(MODEL_UNIT_STATUS, line);
    send_text(MODEL_AGAIN, g_job != JOB_NONE ? T_AGAIN_BUSY : T_AGAIN);
    send_rows(from, MODEL_FAULTS, r);
}
static void fault_page() {
    char title[LINE], text[LINE], state[LINE], sign[LINE], unit[LINE];
    int i = g_unit, code = g_fault;
    unsigned n;
    title[0] = text[0] = state[0] = sign[0] = unit[0] = 0;
    if (i < 0 || code < 0) return;
    n = put(title, 0, kDgUnits[i].tag); n = put(title, n, "  "); dg_put_hex(title, n, LINE, (unsigned)code, 4);
    {
        Lock l;
        const DgUnit* u = unit_shown();
        const DgFault* f = 0;
        for (int k = 0; u && !f && k < u->n; ++k) if (u->f[k].code == code) f = &u->f[k];
        if (f) {
            const char* x = dg_fault_text(u, f, g_ru);
            put(text, 0, *x ? x : tr(T_NO_TEXT));
            int now = f->status & DG_ST_NOW, stored = f->status & DG_ST_STORED;
            n = put(state, 0, T_STATE); n = put(state, n, now && stored ? T_ST_NOW_STORED : now ? T_ST_NOW : T_ST_STORED);
            if (f->status & DG_ST_LAMP) put(state, n, T_LAMP);
            int s = f->status & 15;
            n = put(sign, 0, T_SIGN);
            put(sign, n, s == 1 ? T_SIGN_HIGH : s == 2 ? T_SIGN_LOW : s == 4 ? T_SIGN_LOST : s == 8 ? T_SIGN_ODD : T_SIGN_NONE);
            n = put(unit, 0, T_UNIT); n = put(unit, n, unit_name(i));
            if (u->sgbd[0]) { n = put(unit, n, ", "); put(unit, n, u->sgbd); }
        } else put(text, 0, T_NONE);   /* gone since: the unit has been read again */
    }
    send_text(MODEL_FAULT_TITLE, title); send_text(MODEL_FAULT_TEXT, text); send_text(MODEL_FAULT_STATE, state);
    send_text(MODEL_FAULT_SIGN, sign); send_text(MODEL_FAULT_UNIT, unit);
}

/* ---- the worker ---- */
static void log_job(const char* what, int r) {
    char t[160];
    unsigned n = put(t, 0, what);
    n = dg_put(t, n, sizeof t, ", result "); n = dg_put_int(t, n, sizeof t, r);
    n = dg_put(t, n, sizeof t, ", tester "); n = dg_put_hex(t, n, sizeof t, dg_route, 2);
    n = dg_put(t, n, sizeof t, ", engine "); dg_put_int(t, n, sizeof t, g_engine);
    dg_log(t);
}
static void job_scan() {
    int engine = 0, i;
    dg_log_start();
    dg_log("=== scan, DGPlugin " DG_VERSION);
    dg_log(hmi.lists_ok && hmi.textdb && hmi.on_map ? "HmiMain: all functions found" : "HmiMain: some functions are missing");
    int r = dg_scan(&g_read, &engine);
    if (!r || g_read.n) {
        Lock l;
        dg_result_clear(&g_shown);
        for (i = 0; i < g_read.n; ++i) { g_shown.u[i] = g_read.u[i]; g_read.u[i].texts = 0; }   /* the texts change owner */
        g_shown.n = g_read.n; g_read.n = 0;
        order_units();
        g_from_unit = 0; g_from_fault = 0;
    } else {   /* nothing new: what was shown would look like the result of this scan */
        Lock l;
        dg_result_clear(&g_shown);
    }
    g_engine = engine; g_end = r;
    log_job("=== scan ended", r);
}
static void job_one() {
    int r = 0, found;
    { Lock l; const DgUnit* u = unit_shown(); found = u != 0; if (u) g_one = *u; }
    if (!found) return;
    g_one.texts = 0;
    dg_log("=== one unit");
    r = dg_rescan(&g_one);
    log_job("=== one unit ended", r);
    if (r) { dg_free(g_one.texts); g_one.texts = 0; g_one.n = 0; g_one.more = 0; g_one.read = DG_READ_NO_ANSWER; if (r == DG_CANCELLED) return; }
    Lock l;
    DgUnit* u = unit_shown();
    if (!u) { dg_free(g_one.texts); g_one.texts = 0; return; }
    dg_free(u->texts);
    *u = g_one;
    g_one.texts = 0;
    order_units();
    g_from_fault = 0;
}
static void* worker(void*) {
    if (g_job == JOB_SCAN) job_scan(); else job_one();
    g_job = JOB_NONE;       /* from here on a new job may start; it would send the same pages, so wait for ours first */
    return 0;
}
/* The pages after a job: on the worker's thread, but before the next job can start. */
static volatile int g_sending = 0;
static void* worker_main(void*) {
    g_sending = 1;
    worker(0);
    main_page(FROM_WORKER);
    if (g_unit >= 0) unit_page(FROM_WORKER);
    if (g_fault >= 0) fault_page();
    g_sending = 0;
    return 0;
}
static int job_start(int job) {
    pthread_t id;
    if (g_job != JOB_NONE || g_sending) return 0;
    dg_cancel = 0;
    dg_progress.unit = -1; dg_progress.faults = 0; dg_progress.step = 0;
    g_job = job;
    g_sending = 1;
    if (pthread_create(&id, 0, &worker_main, 0)) { g_job = JOB_NONE; g_sending = 0; return -1; }
    pthread_detach(id);
    return 1;
}

/* ---- handlers (HmiMain's thread) ---- */
/* The row pressed, from 0: 4 bytes big-endian after the action's own 2 (read already, or not); -1 not readable. */
static int row_pressed(const bmw::Parcel& p) {
    unsigned char b[6] = {0, 0, 0, 0, 0, 0};
    unsigned all = hmi.avail ? hmi.avail(&p) : 0, n = 0;
    if (!hmi.u8 || (all != 4 && all != 6)) return -1;
    while (n < all && hmi.u8(&p, b[n])) ++n;
    if (n != all) return -1;
    const unsigned char* v = b + (all - 4);
    if (v[0] || v[1] || v[2]) return -1;
    return v[3];
}
static bool on_read(void*, const bmw::Parcel&) {
    if (g_job == JOB_SCAN) dg_cancel = 1;
    else if (job_start(JOB_SCAN) < 0) { send_text(MODEL_STATUS, T_NO_THREAD); return true; }
    main_status();
    return true;
}
static bool on_again(void*, const bmw::Parcel&) {
    if (g_unit >= 0) job_start(JOB_ONE);
    send_text(MODEL_AGAIN, g_job != JOB_NONE ? T_AGAIN_BUSY : T_AGAIN);
    return true;
}
/* Which item a row is: >= 0, or -1 nothing (*from is then the new first row if it was "previous" or "next"). */
static int item_of(int pressed, int all, volatile int* from, int* moved) {
    Window w = window(*from, all);
    *moved = 0;
    if (pressed < 0) return -1;
    if (w.prev && pressed-- == 0) { *from = w.from > ROWS ? w.from - ROWS : 0; *moved = 1; return -1; }
    if (pressed < w.to - w.from) return w.from + pressed;
    if (w.next && pressed == w.to - w.from) { *from = w.to; *moved = 1; }
    return -1;
}
static bool on_unit_row(void* app, const bmw::Parcel& p) {
    int moved, unit = -1;
    int pressed = row_pressed(p);
    { Lock l; int i = item_of(pressed, g_shown.n, &g_from_unit, &moved); if (i >= 0) unit = g_shown.u[g_order[i]].name; }
    if (moved) main_list(FROM_HMI);
    if (unit < 0) return true;
    g_unit = unit; g_fault = -1; g_from_fault = 0;
    unit_page(FROM_HMI);
    static_cast<bmw::PluginApp*>(app)->triggerEvent(EVENT_UNIT);
    return true;
}
static bool on_fault_row(void* app, const bmw::Parcel& p) {
    int moved = 0, code = -1;
    int pressed = row_pressed(p);
    {
        Lock l;
        const DgUnit* u = unit_shown();
        int i = u ? item_of(pressed, u->n, &g_from_fault, &moved) : -1;
        if (i >= 0) code = u->f[i].code;
    }
    if (moved) unit_page(FROM_HMI);
    if (code < 0) return true;
    g_fault = code;
    fault_page();
    static_cast<bmw::PluginApp*>(app)->triggerEvent(EVENT_FAULT);
    return true;
}
static void page_opened(int page) {
    language_read();
    if (page == PAGE_MAIN) main_page(FROM_HMI);
    else if (page == PAGE_UNIT) unit_page(FROM_HMI);
    else fault_page();
}
template <int Page> static bool on_focus_map(void*, const KeyMap&) { page_opened(Page); return false; }
template <int Page> static bool on_focus(void*, const bmw::Parcel&) { page_opened(Page); return false; }
template <int Page> static void focus_handlers(bmw::PluginApp* app, unsigned first) {
    if (hmi.on_map) {
        KeyHandler h = {app, &on_focus_map<Page>};
        hmi.on_map(app, Page, EVENT_FOCUS, h);
        hmi.on_map(app, first, EVENT_FOCUS, h);
        return;
    }
    Handler h; h.object = app; h.stub = &on_focus<Page>;
    app->addHandler(Page, EVENT_FOCUS, h);
    app->addHandler(first, EVENT_FOCUS, h);
}
static void action(bmw::PluginApp* app, unsigned id, bool (*stub)(void*, const bmw::Parcel&)) {
    Handler h; h.object = app; h.stub = stub;
    app->addHandler(id, h);
}

} /* anonymous namespace */

/* What dg_moip.h and dg_core.h call back (worker thread). */
static void dg_progress_changed(void) { main_status(); }

static void dg_log(const char* text) {
    char b[320];
    unsigned n = dg_put_int(b, 0, sizeof b - 1, (int)dg_now());
    n = dg_put(b, n, sizeof b - 1, " "); n = dg_put(b, n, sizeof b - 1, text);
    b[n++] = '\n';
    dg_log_line(b, n);
}
static void dg_log_bytes(const char* what, unsigned addr, const unsigned char* a, unsigned len) {
    char b[320];
    unsigned i, n = dg_put(b, 0, sizeof b, what);
    n = dg_put(b, n, sizeof b, " "); n = dg_put_hex(b, n, sizeof b, addr, 2); n = dg_put(b, n, sizeof b, ":");
    for (i = 0; i < len; ++i) {
        if (n + 8 > 300) { dg_log(b); n = dg_put(b, 0, sizeof b, "  ..."); }
        n = dg_put(b, n, sizeof b, " "); n = dg_put_hex(b, n, sizeof b, a[i], 2);
    }
    dg_log(b);
}


extern "C" void* dg_create(bmw::IDispatcher& dispatcher, const char* name,
                           const bmw::Bundle& dependencies, const bmw::Bundle& parameters) {
    if (!name || !*name) return 0;
    bmw::PluginApp* app = new bmw::PluginApp(dispatcher, bmw::BasicString<char>(name), dependencies, parameters);
    if (!app) return 0;
    hmi_find();
    action(app, ACTION_READ, &on_read);
    action(app, ACTION_UNIT_ROW, &on_unit_row);
    action(app, ACTION_AGAIN, &on_again);
    action(app, ACTION_FAULT_ROW, &on_fault_row);
    focus_handlers<PAGE_MAIN>(app, PAGE_MAIN_FIRST);
    focus_handlers<PAGE_UNIT>(app, PAGE_UNIT_FIRST);
    focus_handlers<PAGE_FAULT>(app, PAGE_FAULT_FIRST);
    g_app = app;
    return app;
}
extern "C" void dg_destroy(void* app) {
    if (!app) return;
    g_app = 0;                      /* nothing is sent any more */
    dg_cancel = 1;
    for (int i = 0; i < 50 && (g_job != JOB_NONE || g_sending); ++i) dg_sleep_ms(20);
    typedef void (*DeletingDestructor)(void*);
    (*reinterpret_cast<DeletingDestructor**>(app))[1](app);
}

extern "C" {
struct CicPluginAppInfo {
    unsigned int opaque[3];
    void* (*create)(bmw::IDispatcher&, const char*, const bmw::Bundle&, const bmw::Bundle&);
    void (*destroy)(void*);
};
typedef char descriptor_must_be_20_bytes[sizeof(CicPluginAppInfo) == 20 ? 1 : -1];
extern CicPluginAppInfo pluginAppInfo;
CicPluginAppInfo pluginAppInfo = {{0, 0, 0}, &dg_create, &dg_destroy};
}
