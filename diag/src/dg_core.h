/* dg_core.h: which control units there are, what they answer, their fault texts. No HMI here.
 *
 * A scan opens the diagnosis service, finds the tester address that reaches the engine unit (F7, FA, F2, F4, then F1:
 * on an E90 the first two reach PT-CAN, F4 K-CAN only; on an E60 of 05.2006 F7 reaches K-CAN, PT-CAN is open), asks
 * every address of kDgUnits for its identification, a silent one that has a diagnosis model of its own (MOST) once more
 * through that, and each unit that answers for its fault list. The texts come from the catalogue on the hard disk
 * (diag/tools/catalog.py makes it from the owner's own SGBDs):
 *   DG_DIR/ecu.txt          ADDR <tab> DIAG <tab> VAR|* <tab> SGBD
 *   DG_DIR/dtc/<SGBD>.txt   CODE <tab> Russian <tab> English
 * Without it codes are shown without a text. All file reading is on the worker thread. */
#ifndef DG_CORE_H
#define DG_CORE_H

enum { DG_UNITS = 64, DG_FAULTS = 120, DG_SGBD = 16 };
enum { DG_IDENT_MS = 600, DG_ENGINE_MS = 1500, DG_LIST_MS = 3000 };

typedef struct { unsigned char addr; const char* tag; const char* ru; const char* en; } DgName;
/* The addresses asked, in this order: E60 units and what the CIC adds. */
static const DgName kDgUnits[] = {
    {0x12, "DDE", "Двигатель", "Engine"},
    {0x18, "EGS", "Коробка передач", "Transmission"},
    {0x29, "DSC", "Тормоза и стабилизация", "Brakes and stability"},
    {0x17, "EKP", "Топливный насос", "Fuel pump"},
    {0x00, "KGM", "Шлюз кузова", "Body gateway"},
    {0x40, "CAS", "Доступ и запуск", "Car access"},
    {0x60, "KOMBI", "Приборная панель", "Instrument cluster"},
    {0x01, "ACSM", "Подушки безопасности", "Airbags"},
    {0x02, "SZL", "Подрулевой блок", "Steering column"},
    {0x70, "LM", "Свет", "Lights"},
    {0x72, "KBM", "Кузовная электроника", "Body module"},
    {0x78, "IHKA", "Климат", "Climate"},
    {0x7A, "SHZH", "Догреватель", "Auxiliary heating"},
    {0x64, "PDC", "Парктроник", "Parking sensors"},
    {0x65, "SZM", "Панель переключателей", "Centre console switches"},
    {0x67, "ZBE", "Контроллер iDrive", "iDrive controller"},
    {0x44, "SHD", "Люк", "Sunroof"},
    {0x45, "RLS", "Датчик дождя и света", "Rain and light sensor"},
    {0x41, "DWA", "Сигнализация", "Alarm"},
    {0x43, "MPM", "Питание", "Power module"},
    {0x6D, "SM FA", "Сиденье водителя", "Driver's seat"},
    {0x6E, "SM BF", "Сиденье пассажира", "Passenger's seat"},
    {0x59, "ALBV FA", "Боковины сиденья водителя", "Active backrest, driver"},
    {0x5A, "ALBV BF", "Боковины сиденья пассажира", "Active backrest, passenger"},
    {0x6B, "HKL", "Крышка багажника", "Boot lid"},
    {0x20, "RDC", "Давление в шинах", "Tyre pressure"},
    {0x22, "ALC", "Адаптивный свет", "Adaptive headlights"},
    {0x5F, "FLA", "Дальний свет", "High-beam assistant"},
    {0x21, "ACC", "Активный круиз", "Active cruise control"},
    {0x16, "AFS", "Активное рулевое", "Active steering"},
    {0x23, "ARS", "Стабилизаторы", "Active roll stabilisation"},
    {0x19, "VGSG", "Раздаточная коробка", "Transfer case"},
    {0x1C, "LDM", "Управление тягой", "Longitudinal dynamics"},
    {0x38, "EHC", "Пневмоподвеска", "Air suspension"},
    {0x39, "EDC", "Амортизаторы", "Damper control"},
    {0x27, "PGS", "Комфортный доступ", "Comfort access"},
    {0x5D, "TLC", "Контроль полосы", "Lane departure"},
    {0x5E, "GWS", "Селектор АКПП", "Gear selector"},
    {0x57, "NVE", "Ночное видение", "Night vision"},
    {0x71, "AHM", "Прицеп", "Trailer"},
    {0x62, "CIC GW", "Шлюз CIC", "CIC gateway"},
    {0x63, "CIC", "Головное устройство", "Head unit"},
    {0xA0, "CIC HD", "Диск CIC", "CIC hard disk"},
    {0x73, "CID", "Экран", "Central display"},
    {0x3D, "HUD", "Проекция", "Head-up display"},
    {0x37, "AMP", "Усилитель", "Amplifier"},
    {0x3C, "CDC", "CD-чейнджер", "CD changer"},
    {0x36, "TEL", "Телефон (Combox)", "Telephone (Combox)"},
    {0x55, "ULF", "Громкая связь", "Hands-free"},
    {0x4B, "VM", "Видеомодуль", "Video module"},
    {0x47, "ANT", "Антенны", "Antennas"},
    {0x3F, "ASK", "Аудиоконтроллер", "Audio controller"},
    {0x5B, "DAB", "Цифровое радио", "Digital radio"},
    {0x35, "SVS", "Голосовое управление", "Voice control"}
};
enum { DG_ASKED = sizeof kDgUnits / sizeof kDgUnits[0] };
typedef char dg_units_fit[(int)DG_ASKED <= (int)DG_UNITS ? 1 : -1];

/* KWP2000 status of a fault, as the SGBDs read it (FARTTEXTE): bits 0-3 symptom, bit 4 test conditions not met yet,
 * bits 5-6 storage state, bit 7 a warning lamp. */
enum { DG_ST_STORED = 0x20, DG_ST_NOW = 0x40, DG_ST_LAMP = 0x80 };
typedef struct { unsigned short code; unsigned char status; unsigned short text; } DgFault;   /* text: into DgUnit.texts, 0 none */
enum { DG_READ_OK, DG_READ_NO_ANSWER, DG_READ_REFUSED };
typedef struct {
    unsigned char name;           /* index in kDgUnits */
    unsigned char read;           /* DG_READ_* */
    unsigned char more;           /* the unit has more faults than fit */
    unsigned char model;          /* it answered through its own model 06/<address>, not the tester's */
    unsigned short diag;
    char var[3];
    char sgbd[DG_SGBD];           /* "" not in the catalogue */
    int n;
    DgFault f[DG_FAULTS];
    char* texts;                  /* malloc: a byte unused, then "Russian\0English\0"... ; 0 none */
} DgUnit;
typedef struct { int n; DgUnit u[DG_UNITS]; } DgResult;

/* Where a scan is: for the page. */
typedef struct { volatile int step, all, faults, found; volatile int unit; } DgProgress;
static DgProgress dg_progress;
static void dg_progress_changed(void);    /* the plugin's: worker thread */

static void* dg_alloc(unsigned n);
static void dg_free(void* p);
/* A whole file, NUL-terminated (dg_free it), or 0: missing, empty or over 512 KB. */
static char* dg_read_file(const char* path);

static unsigned dg_put(char* b, unsigned n, unsigned cap, const char* s) {
    while (*s && n + 1 < cap) b[n++] = *s++;
    if (cap) b[n] = 0;
    return n;
}
static unsigned dg_put_hex(char* b, unsigned n, unsigned cap, unsigned v, int digits) {
    while (digits-- > 0 && n + 1 < cap) b[n++] = "0123456789ABCDEF"[(v >> (4 * digits)) & 15];
    if (cap) b[n] = 0;
    return n;
}
static unsigned dg_put_int(char* b, unsigned n, unsigned cap, int v) {
    char t[12]; int k = 0;
    unsigned u = v < 0 ? (unsigned)-v : (unsigned)v;
    if (v < 0 && n + 1 < cap) b[n++] = '-';
    do { t[k++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (k && n + 1 < cap) b[n++] = t[--k];
    if (cap) b[n] = 0;
    return n;
}

/* ---- answers ---- */
/* 5A 80, then: 6 bytes part number, hardware, coding index, diagnosis index (2), variant (2 ASCII)... */
static int dg_parse_ident(DgUnit* u, const unsigned char* a, unsigned n) {
    if (n < 14 || a[0] != 0x5A || a[1] != 0x80) return 0;
    u->diag = (unsigned short)((a[10] << 8) | a[11]);
    u->var[0] = a[12] > ' ' && a[12] < 0x7F ? (char)a[12] : '-';
    u->var[1] = a[13] > ' ' && a[13] < 0x7F ? (char)a[13] : '-';
    u->var[2] = 0;
    return 1;
}
/* 58 NN, then NN times code (2) and status. Records without a storage state ("not occurred") are no faults. The count
 * byte is not trusted over the bytes that came. */
static void dg_parse_faults(DgUnit* u, const unsigned char* a, unsigned n) {
    unsigned i;
    u->n = 0; u->more = 0; u->read = DG_READ_REFUSED;
    if (n < 2 || a[0] != 0x58) return;
    u->read = DG_READ_OK;
    for (i = 2; i + 3 <= n; i += 3) {
        if (!(a[i + 2] & (DG_ST_STORED | DG_ST_NOW))) continue;
        if (u->n >= DG_FAULTS) { u->more = 1; break; }
        u->f[u->n].code = (unsigned short)((a[i] << 8) | a[i + 1]);
        u->f[u->n].status = a[i + 2];
        u->f[u->n].text = 0;
        ++u->n;
    }
    if ((unsigned)a[1] * 3 + 2 > n) u->more = 1;
}

/* ---- catalogue ---- */
static int dg_hex(const char* s, int digits, unsigned* v) {
    unsigned r = 0;
    for (; digits > 0; --digits, ++s) {
        unsigned c = (unsigned char)*s;
        if (c >= '0' && c <= '9') c -= '0';
        else if (c >= 'A' && c <= 'F') c -= 'A' - 10;
        else if (c >= 'a' && c <= 'f') c -= 'a' - 10;
        else return 0;
        r = (r << 4) | c;
    }
    *v = r;
    return 1;
}
static const char* dg_next_line(const char* p) {
    while (*p && *p != '\n') ++p;
    return *p ? p + 1 : p;
}
/* The unit's SGBD in ecu.txt: the row of its address, diagnosis index and variant (* any). */
static void dg_find_sgbd(DgUnit* u, const char* cat) {
    const char* p;
    unsigned a, d, k;
    u->sgbd[0] = 0;
    for (p = cat; p && *p; p = dg_next_line(p)) {
        if (!dg_hex(p, 2, &a) || p[2] != '\t' || !dg_hex(p + 3, 4, &d) || p[7] != '\t') continue;
        if (a != kDgUnits[u->name].addr || d != u->diag) continue;
        const char* v = p + 8;
        if (*v == '*') ++v;
        else if (v[0] == u->var[0] && v[1] == u->var[1]) v += 2;
        else continue;
        if (*v++ != '\t') continue;
        for (k = 0; k + 1 < DG_SGBD && v[k] > ' '; ++k) u->sgbd[k] = v[k];
        u->sgbd[k] = 0;
        return;
    }
    if (cat) {
        char t[80]; unsigned n = dg_put(t, 0, sizeof t, "catalogue: no SGBD for address ");
        n = dg_put_hex(t, n, sizeof t, kDgUnits[u->name].addr, 2); n = dg_put(t, n, sizeof t, " diag ");
        n = dg_put_hex(t, n, sizeof t, u->diag, 4); n = dg_put(t, n, sizeof t, " var "); dg_put(t, n, sizeof t, u->var);
        dg_log(t);
    }
}
/* The texts of the unit's faults, out of its dtc file. */
static void dg_find_texts(DgUnit* u) {
    char path[64];
    unsigned n, all = 1, at = 1;
    int i, pass;
    if (!u->n || !u->sgbd[0]) return;
    n = dg_put(path, 0, sizeof path, DG_DIR "/dtc/");
    n = dg_put(path, n, sizeof path, u->sgbd);
    dg_put(path, n, sizeof path, ".txt");
    char* file = dg_read_file(path);
    if (!file) { dg_log("catalogue: no fault texts:"); dg_log(path); return; }
    for (pass = 0; pass < 2; ++pass) {          /* first how much, then the texts */
        const char* p;
        for (p = file; *p; p = dg_next_line(p)) {
            unsigned code, len = 0, k;
            if (!dg_hex(p, 4, &code) || p[4] != '\t') continue;
            for (i = 0; i < u->n && u->f[i].code != code; ++i) {}
            if (i == u->n) continue;
            while (p[5 + len] && p[5 + len] != '\n') ++len;
            if (!pass) { all += len + 2; continue; }
            if (u->f[i].text || at + len + 2 > all) continue;
            int tabs = 0;
            unsigned from = at;
            for (k = 0; k < len; ++k) {
                char c = p[5 + k];
                if (c == '\r') continue;
                if (c == '\t') { if (tabs++) break; c = 0; }
                u->texts[at++] = c;
            }
            u->texts[at++] = 0;
            if (!tabs) u->texts[at++] = 0;      /* no English: an empty one */
            for (; i < u->n; ++i) if (u->f[i].code == code) u->f[i].text = (unsigned short)from;
        }
        if (!pass) {
            if (all < 2 || all > 0xFFFF || !(u->texts = (char*)dg_alloc(all))) break;
            u->texts[0] = 0;
        }
    }
    dg_free(file);
}
/* The text of a fault: Russian or English, the other if that one is empty, "" if there is none. */
static const char* dg_fault_text(const DgUnit* u, const DgFault* f, int ru) {
    if (!u->texts || !f->text) return "";
    const char* r = u->texts + f->text;
    const char* e = r;
    while (*e) ++e;
    ++e;
    return ru ? (*r ? r : e) : (*e ? e : r);
}

/* ---- asking ---- */
static DgMoip dg_moip = {-1, 0, 0, 0, 0, {0}, 0, 0, {0}};
static unsigned dg_route = 0;             /* the tester address in use, 0 none found yet */
static unsigned char dg_answer[DG_ANSWER_MAX];

static int dg_ident(unsigned addr, DgUnit* u, long wait, int own_model = 0) {
    int r = dg_ask(&dg_moip, own_model ? addr : dg_moip.tester, addr, kDgIdent, sizeof kDgIdent, dg_answer, sizeof dg_answer, wait);
    if (r > 0) dg_log_bytes(own_model ? "ident by model" : "ident", addr, dg_answer, (unsigned)r);
    if (r > 0 && u && !dg_parse_ident(u, dg_answer, (unsigned)r)) { u->diag = 0; u->var[0] = u->var[1] = '-'; u->var[2] = 0; }
    return r;
}
/* F2 is the tester of BMW's own remote diagnosis in the CIC, and on some E60s the only one the gateway lets through to
 * PT-CAN. One unanswered request is not enough to say it does not: engine, gearbox, DSC and fuel pump are asked in turn,
 * DG_F2_ROUNDS times. 1: the engine answered; 0: it did not (the others are in the log); DG_LOST, DG_CANCELLED. */
enum { DG_F2_ROUNDS = 4, DG_F2_MS = 2000 };
static int dg_f2_again() {
    static const unsigned char kPt[] = {0x12, 0x18, 0x29, 0x17};
    for (int round = 1; round <= DG_F2_ROUNDS; ++round) {
        char t[120]; unsigned n = dg_put(t, 0, sizeof t, "route: tester F2 again ");
        int engine = 0;
        n = dg_put_int(t, n, sizeof t, round);
        for (unsigned i = 0; i < sizeof kPt; ++i) {
            int r = dg_ident(kPt[i], 0, DG_F2_MS);
            if (r == DG_LOST || r == DG_CANCELLED) return r;
            n = dg_put(t, n, sizeof t, ", "); n = dg_put_hex(t, n, sizeof t, kPt[i], 2);
            n = dg_put(t, n, sizeof t, ": "); n = dg_put_int(t, n, sizeof t, r);
            if (!i && r > 0) { engine = 1; break; }
        }
        dg_log(t);
        if (engine) return 1;
    }
    return 0;
}
/* Find the tester. 0 and dg_moip open; or DG_* why not (DG_NO_ANSWER: the service works, no unit answered). */
enum { DG_NO_ANSWER = -8 };
static int dg_find_route(int* engine) {
    /* F1, the address of a tester on the OBD socket, last: the CIC does not list it. */
    static const unsigned char kTesters[] = {0xF7, 0xFA, 0xF2, 0xF4, 0xF1};
    int i, why = DG_NO_ANSWER, best = -1;
    *engine = 0;
    for (i = 0; i < (int)sizeof kTesters; ++i) {
        int r = dg_open(&dg_moip, kTesters[i], 10000);
        if (r) {
            char t[80]; unsigned n = dg_put(t, 0, sizeof t, "route: tester ");
            n = dg_put_hex(t, n, sizeof t, kTesters[i], 2); n = dg_put(t, n, sizeof t, " open ");
            dg_put_int(t, n, sizeof t, r); dg_log(t);
            if (r != DG_LOST) return r;
            why = r;
            continue;
        }
        if (!i) {   /* once: the diagnosis models the CIC has */
            char t[220]; unsigned k, n = dg_put(t, 0, sizeof t, "route: models 06/");
            for (k = 0; k < 256; ++k) if (dg_has_model(&dg_moip, k)) { n = dg_put(t, n, sizeof t, " "); n = dg_put_hex(t, n, sizeof t, k, 2); }
            dg_log(t);
        }
        int dde = dg_ident(0x12, 0, DG_ENGINE_MS);
        {
            char t[60]; unsigned n = dg_put(t, 0, sizeof t, "route: tester ");
            n = dg_put_hex(t, n, sizeof t, kTesters[i], 2); n = dg_put(t, n, sizeof t, ", engine "); dg_put_int(t, n, sizeof t, dde); dg_log(t);
        }
        if (dde == 0 && kTesters[i] == 0xF2 && best >= 0) dde = dg_f2_again();   /* a body unit answered: the service works */
        if (dde == DG_CANCELLED) { dg_close(&dg_moip); return dde; }
        if (dde > 0) { *engine = 1; dg_route = kTesters[i]; return 0; }
        if (dde == DG_LOST) why = DG_LOST;
        if (best < 0 && dde != DG_LOST) {
            int body = dg_ident(0x40, 0, DG_IDENT_MS);
            if (body == 0 || body == DG_MOST_ERROR) body = dg_ident(0x60, 0, DG_IDENT_MS);
            if (body == DG_CANCELLED) { dg_close(&dg_moip); return body; }
            if (body > 0) best = i;
            else if (body == DG_LOST) why = DG_LOST;
        }
        dg_close(&dg_moip);
    }
    if (best < 0) return why;
    dg_route = kTesters[best];
    return dg_open(&dg_moip, dg_route, 10000);
}
/* A unit's faults and their texts. 0, or DG_LOST / DG_CANCELLED. */
static int dg_read_unit(DgUnit* u, const char* cat) {
    unsigned addr = kDgUnits[u->name].addr;
    u->n = 0; u->more = 0; u->texts = 0;
    dg_find_sgbd(u, cat);
    int r = dg_ask(&dg_moip, u->model ? addr : dg_moip.tester, addr, kDgFaults, sizeof kDgFaults, dg_answer, sizeof dg_answer, DG_LIST_MS);
    if (r == DG_LOST || r == DG_CANCELLED) return r;
    if (r <= 0) { u->read = DG_READ_NO_ANSWER; return 0; }
    dg_log_bytes("faults", addr, dg_answer, (unsigned)r);
    dg_parse_faults(u, dg_answer, (unsigned)r);
    dg_find_texts(u);
    return 0;
}
static void dg_result_clear(DgResult* r) {
    int i;
    for (i = 0; i < r->n; ++i) if (r->u[i].texts) { dg_free(r->u[i].texts); r->u[i].texts = 0; }
    r->n = 0;
}
/* The connection again after it was lost, twice in a scan at most. */
static int dg_reopen(int* lost) {
    dg_close(&dg_moip);
    if (++*lost > 2) return DG_LOST;
    dg_log("moip: connection lost, opened again");
    return dg_open(&dg_moip, dg_route, 10000);
}
/* The whole car. 0, or DG_* why not; with DG_LOST and DG_CANCELLED out holds what was read until then. */
static int dg_scan(DgResult* out, int* engine) {
    int i, r, lost = 0;
    dg_result_clear(out);
    dg_progress.step = 0; dg_progress.all = DG_ASKED; dg_progress.found = 0; dg_progress.faults = 0; dg_progress.unit = -1;
    dg_progress_changed();
    r = dg_find_route(engine);
    if (r) return r;
    char* cat = dg_read_file(DG_DIR "/ecu.txt");
    if (!cat) dg_log("catalogue: " DG_DIR "/ecu.txt not there");
    for (i = 0; i < DG_ASKED && !r; ++i) {
        DgUnit* u = &out->u[out->n];
        unsigned addr = kDgUnits[i].addr;
        u->name = (unsigned char)i;
        u->texts = 0;
        u->model = 0;
        dg_progress.step = i + 1; dg_progress.unit = i;
        dg_progress_changed();
        for (;;) {
            r = dg_ident(addr, u, addr == 0x12 ? DG_ENGINE_MS : DG_IDENT_MS, u->model);
            if ((r == 0 || r == DG_MOST_ERROR) && !u->model && dg_has_model(&dg_moip, addr)) {
                u->model = 1;
                r = dg_ident(addr, u, DG_ENGINE_MS, 1);
            }
            if (r > 0) r = dg_read_unit(u, cat);
            else if (r != DG_LOST && r != DG_CANCELLED) { u = 0; r = 0; }      /* not in this car */
            if (r != DG_LOST) break;
            r = dg_reopen(&lost);
            if (r) break;
        }
        if (r || !u) continue;
        ++out->n;
        dg_progress.found = out->n;
        dg_progress.faults += u->n;
    }
    dg_free(cat);
    dg_close(&dg_moip);
    return r;
}
/* One unit again: into u, whose name and identification are kept. 0, or DG_*. */
static int dg_rescan(DgUnit* u) {
    int engine, r, lost = 0;
    r = dg_route ? dg_open(&dg_moip, dg_route, 10000) : dg_find_route(&engine);
    if (r) return r;
    char* cat = dg_read_file(DG_DIR "/ecu.txt");
    while ((r = dg_read_unit(u, cat)) == DG_LOST) if ((r = dg_reopen(&lost)) != 0) break;
    dg_free(cat);
    dg_close(&dg_moip);
    return r;
}

#endif
