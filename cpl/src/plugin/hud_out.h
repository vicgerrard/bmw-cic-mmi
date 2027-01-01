/* The phone's next turn in BMW's own display for it. Included by cpl_hmi.cpp; after wdijahah/bmw-cic-mmi PR 36 (m-zeb) and
 * PR 207 (FullBashes), which draw into the F-series cluster. hud_arrow.h has the pictures and the command bytes.
 *
 * E60 / E61 / E63 / E64 with option 610: the head-up display is itself on the MOST ring (HUD_Terminal, FBlock 0x82) and BMW's
 * navigation draws into it from its own process (coding GUIDING_KOMBI_HUD = rueko_mit_hud, renderer kind 1: one frame).
 * The F-series cluster has the same block (l6_kombi_hud, kind 2: two frames).
 *
 * Sent through HmiMain's own proxy (CPxyHUD_Terminal). BMW's navigation goes first: nothing is sent while its guidance is
 * on (CRG_GuidanceActive), or as long as that is not known. Nothing at all happens unless every check holds: the 12
 * functions of HmiMain by their bytes, BMW's navigation program by its bytes, its renderer object with the areas' numbers.
 *
 * arrows.on: draw. hudinfo.on: only look and write down what was found (nothing hooked, nothing sent). */
struct HudBuild { const char* name; unsigned long unknown_fn; HudCode code[12]; };
static const HudBuild kHudBuilds[] = {
    {"B1107-501-1123B", 0x08d0c960UL, {
        {0x08ce691cUL, 0x3a, 0xf3ddadc0u},    /* the proxy, 0 if there is none */
        {0x08d1e904UL, 0x2a, 0x8bc69e75u},    /* message: make */
        {0x08d1a3a8UL, 0xc2, 0xa4112d55u},    /*          address */
        {0x08d1df84UL, 0x20, 0x86584b49u},    /*          add 16 bits */
        {0x08d1de34UL, 0x20, 0x16478591u},    /*          add 8 bits */
        {0x08d1a490UL, 0xa6, 0xe98ef3e2u},    /*          send */
        {0x0820cac0UL, 0x14, 0xed2848d2u},    /*          end */
        {0x08d15dccUL, 0xe8, 0xed3900e7u},    /* a message comes in: entry 11 is called with it in r11 */
        {0x08c103ccUL, 0x3a, 0xc10c1b1eu},    /* the navigation's proxy, as BMW's menus get it; 0 if there is none */
        {0x08d08108UL, 0x3ac, 0xf7330806u},   /* CSvcPlatformHB: a MOST message to the gateway (vtable entry 18) */
        {0x08d07060UL, 0x52, 0xd9eec5fau},    /* the gateway's channel: open? */
        {0x08d070bcUL, 0x90, 0x0e9fcb70u}}},  /*                        write */
    {"B1107-501-1123S", 0x08d0dd28UL, {
        {0x08ce7ce4UL, 0x3a, 0xf3ddadc0u}, {0x08d1fcccUL, 0x2a, 0x8bc69e75u}, {0x08d1b770UL, 0xc2, 0xa4112d55u},
        {0x08d1f34cUL, 0x20, 0x86584b49u}, {0x08d1f1fcUL, 0x20, 0x16478591u}, {0x08d1b858UL, 0xa6, 0xe98ef3e2u},
        {0x0820cc80UL, 0x14, 0xed2848d2u}, {0x08d17194UL, 0xe8, 0xed3900e7u}, {0x08c11640UL, 0x3a, 0xc10c1b1eu},
        {0x08d094d0UL, 0x3ac, 0x6d1ef3c3u}, {0x08d08428UL, 0x52, 0xd9eec5fau}, {0x08d08484UL, 0x90, 0x0e9fcb70u}}},
    /* Checked against this build's own file (E60, 23 Dec 2026): 11 functions have 1123B's bytes. The gateway's (entry 9)
     * differs in calls to code that did not move with it; read: same arguments, channel, header and open / write. */
    {"B1107-501-1121A", 0x08d0c93cUL, {
        {0x08ce68f8UL, 0x3a, 0xf3ddadc0u}, {0x08d1e8e0UL, 0x2a, 0x8bc69e75u}, {0x08d1a384UL, 0xc2, 0xa4112d55u},
        {0x08d1df60UL, 0x20, 0x86584b49u}, {0x08d1de10UL, 0x20, 0x16478591u}, {0x08d1a46cUL, 0xa6, 0xe98ef3e2u},
        {0x0820cac0UL, 0x14, 0xed2848d2u}, {0x08d15da8UL, 0xe8, 0xed3900e7u}, {0x08c103a8UL, 0x3a, 0xc10c1b1eu},
        {0x08d080e4UL, 0x3ac, 0x3bab59bau}, {0x08d0703cUL, 0x52, 0xd9eec5fau}, {0x08d07098UL, 0x90, 0x0e9fcb70u}}},
};
enum { HUD_FNS = 12 };
static const HudBuild* g_hud_build = 0;            /* the build that runs, all of its code checked */
static const HudCode* g_hud_code = 0;
enum { HUD_PROXY_FN = 1736, HUD_NAV_ACTIVE = 5312, HUD_PER_TICK = 14 };
static volatile int g_hud_ok = 0;                  /* code checked, areas found, switch on */
static int g_hud_info = 0;                         /* hudinfo.on */
static volatile int g_hud_info_due = 0;            /* the channel is to be looked at once, by the HMI thread */
static unsigned long g_hud_vptr = 0, g_hud_nav_vptr = 0;
static HudQueue g_hud_q;
static int g_hud_shown = 0, g_hud_why = -1, g_hud_logged = 0;
static unsigned g_hud_buf = 0; static int g_hud_kind = -1, g_hud_deg = 0, g_hud_exit = 0, g_hud_left = 0;
static char g_hud_dist[8], g_hud_unit[4], g_hud_street[65];
static int g_hud_street_on = 0;
static int g_hud_bar_off = 0;                      /* arrows-bar.off */
static int g_hud_bar = -1, g_hud_bar_span = 0; static unsigned g_hud_bar_m = 0;   /* the value on show, -1: hidden; full at so many metres; the last distance */
static unsigned long* g_hud_slot = 0; static unsigned long g_hud_orig = 0;
static volatile unsigned g_hud_sent = 0, g_hud_good = 0, g_hud_bad = 0;
static volatile unsigned g_hud_bad_fkt = 0, g_hud_bad_op = 0;
typedef int (*HudUnknown)(void*, unsigned);
extern "C" int cpl_hud_answer(void* self, unsigned fkt, const unsigned char* msg) {
    if (msg && *(const unsigned short*)(msg + 6) == fkt && fkt >= 0x200) {
        unsigned op = msg[8];
        if (op == 0x0d || op == 0x0c) g_hud_good = g_hud_good + 1;
        else { g_hud_bad = g_hud_bad + 1; g_hud_bad_fkt = fkt; g_hud_bad_op = op; }
        return 1;                                  /* known: HmiMain makes no error of it */
    }
    return ((HudUnknown)g_hud_orig)(self, fkt);
}
#if defined(__SH4__) || defined(__sh__)
/* The caller keeps the message in r11 (checked by fingerprint): pass it on as the third argument. */
extern "C" int cpl_hud_unknown(void*, unsigned);
__asm__(".text\n\t.align 2\n\t.globl cpl_hud_unknown\n\t.type cpl_hud_unknown,@function\n"
        "cpl_hud_unknown:\n\tmov.l 1f,r0\n\tbraf r0\n\tmov r11,r6\n\tnop\n"
        "1:\t.long cpl_hud_answer-cpl_hud_unknown-6\n");
#else
extern "C" int cpl_hud_unknown(void* self, unsigned fkt) { return cpl_hud_answer(self, fkt, 0); }
#endif
/* Every MOST message of HmiMain comes by here, on its way to the gateway and under the caller's lock. Only our drawing
 * commands are sent by us, with the area kept (hud_gate_message); all others go on as they were. */
enum { HUD_GATE_CHANNEL = 2320 };                  /* the channel, in CSvcPlatformHB */
typedef int (*HudGate)(void*, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, const unsigned char*);
static unsigned long* g_hud_gate_slot = 0; static unsigned long g_hud_gate_orig = 0;
static volatile unsigned g_hud_kept = 0, g_hud_lost = 0;
extern "C" int cpl_hud_gate(void* self, unsigned own, unsigned device, unsigned block, unsigned instance, unsigned fkt, unsigned op,
                            unsigned len, const unsigned char* data) {
    if (hud_is_drawing(block & 255, fkt & 0xffff, op)) {
        unsigned char m[HUD_GATE_BYTES];
        char* channel = (char*)self + HUD_GATE_CHANNEL;
        unsigned n = hud_gate_message(m, device & 0xffff, block & 255, instance & 255, fkt & 0xffff, op, data, len);
        int ok = n && ((int (*)(void*))g_hud_code[10].at)(channel) &&
                 ((int (*)(void*, const void*, unsigned))g_hud_code[11].at)(channel, m, n);
        if (ok) g_hud_kept = g_hud_kept + 1; else g_hud_lost = g_hud_lost + 1;
        return ok;
    }
    return ((HudGate)g_hud_gate_orig)(self, own, device, block, instance, fkt, op, len, data);
}
static void hud_log(int why) {
    static const char* const t[] = {"drawing", "no guidance from the phone", "BMW's navigation guides: ours steps aside",
                                    "BMW's guidance state not known yet", "no channel to the display", "channel not connected"};
    if (why == g_hud_why) return;
    g_hud_why = why;
    char b[80]; unsigned n = put_str(b, 0, "hud: "); n = put_str(b, n, t[why]); b[n] = 0; clog(b);
}
/* HmiMain's proxy if it can send, else 0. */
static char* hud_proxy() {
    char* p = (char*)((void* (*)(int))g_hud_code[0].at)(0);
    if (!p || *(unsigned long*)p != g_hud_vptr) { hud_log(4); return 0; }
    char* fn = p + HUD_PROXY_FN;
    if (*(char**)(fn + 20) != p || *(int*)(p + 88) != 2 || !*(void**)(p + 52)) { hud_log(5); return 0; }
    return fn;
}
static HudAddress g_hud_bmw_at;                    /* BMW's navigation's address of the display */
static int hud_send(char* fn, const HudCmd* c) {
    unsigned long m[16] = {0};
    ((void (*)(void*, int))g_hud_code[1].at)(m, -1);
    int ok = ((int (*)(void*, void*, int))g_hud_code[2].at)(fn, m, 6);
    unsigned char* h = (unsigned char*)m;
    if (g_logs && !g_hud_logged) {
        g_hud_logged = 1;
        char t[120]; unsigned n = put_str(t, 0, "hud: channel device="); n = put_hex(t, n, *(unsigned short*)(h + 2));
        n = put_str(t, n, " block="); n = put_int(t, n, h[4]); n = put_str(t, n, "."); n = put_int(t, n, h[5]);
        n = put_str(t, n, " addressed="); n = put_int(t, n, ok); t[n] = 0; clog(t);
    }
    if (ok && h[4] == 0x82) {
        if (g_hud_bmw_at.known) h[5] = (unsigned char)g_hud_bmw_at.instance;      /* as BMW's navigation says it */
        *(unsigned short*)(h + 6) = c->fkt;
        ok = ((int (*)(void*, unsigned))g_hud_code[3].at)(m, (unsigned)c->b[0] << 8 | c->b[1]);      /* the area */
        for (int i = 2; ok && i < c->len; ++i) ok = ((int (*)(void*, unsigned))g_hud_code[4].at)(m, c->b[i]);
        if (ok) ok = ((int (*)(void*, void*))g_hud_code[5].at)(fn, m);
        if (ok) g_hud_sent = g_hud_sent + 1;
    } else ok = 0;
    ((void (*)(void*))g_hud_code[6].at)(m);
    return ok;
}
/* BMW's own guidance: 1 on, 0 off, -1 not known. Asked of the navigation BMW's menus use, and of the one the GPS data
 * comes from if that is another: on in either is on. */
static int hud_bmw() {
    static int told = 0;
    void* nav[2] = {((void* (*)(int))g_hud_code[8].at)(0), g_nav_obj};
    int state = -1, seen = 0;
    for (int i = 0; i < 2; ++i) {
        if (!nav[i] || (i && nav[1] == nav[0])) continue;
        char* a = (char*)nav[i] + HUD_NAV_ACTIVE;
        seen |= 1 << (4 * i);
        if (*(unsigned long*)a != g_hud_nav_vptr) continue;
        seen |= 2 << (4 * i);
        if (!((int (*)(void*))iba_a(0x08d1ae64UL))(a)) continue;
        seen |= 4 << (4 * i);
        if (*(int*)(a + 124)) return 1;
        state = 0;
    }
    if (g_logs && told != seen + 1) {                      /* per navigation: 1 found, 2 recognised, 4 has a value */
        told = seen + 1;
        char b[80]; unsigned n = put_str(b, 0, "hud: BMW's guidance flag, seen="); n = put_hex(b, n, (unsigned long)seen); b[n] = 0; clog(b);
    }
    return state;
}
static HudAreas g_hud_own;                         /* the frame for the guidance, as read */
static volatile int g_hud_own_ok = 0;
static void hud_nothing_shown() {
    g_hud_shown = 0; g_hud_kind = -1; g_hud_bar = -1; g_hud_bar_span = 0;
    g_hud_dist[0] = g_hud_unit[0] = g_hud_street[0] = 1; g_hud_dist[1] = g_hud_unit[1] = g_hud_street[1] = 0;
}
/* The display refuses everything while it starts (car, 23 Dec 2026: the first 20 commands, 36 to 39 s after the CIC's start,
 * the frame's "show" among them; from 43 s on it took all). So a refusal means: the whole picture again a little later,
 * and a frame whose "hide" was refused is hidden again. */
enum { HUD_REDO_MS = 3000, HUD_REDO_SLOW_MS = 30000, HUD_REDO_FAST = 20, HUD_REDO_MAX = 60 };
static unsigned g_hud_bad_seen = 0; static long g_hud_redo_at = 0; static int g_hud_redos = 0, g_hud_ending = 0; static long g_hud_end_at = 0;
static void hud_forget() { g_hud_q.n = 0; g_hud_ending = 0; g_hud_redo_at = 0; g_hud_bad_seen = g_hud_bad; hud_nothing_shown(); }
static int g_hud_test = 0; static long g_hud_test_at = 0;           /* arrows-test.on: 1 due, 2 on, 0 over or none */
/* Guidance counts only in a session: after an abrupt end it could stay "active" and keep the worker alive. An arrow still
 * up or queued is cleared by the ticks. */
static int hud_needs_tick() {
    struct cpl_guidance g;
    if (!g_hud_ok || !g_hud_own_ok) return 0;
    if (g_hud_shown || g_hud_q.n || g_hud_ending) return 1;
    return g_cp_busy && g_cp_busy() && (g_hud_test || cicplay_guidance(&g));
}
/* The areas' numbers, from the memory of BMW's navigation (another process): only read, once per Connect, on a thread of
 * its own. 0 not looked yet, 1 looking, 2 done. The object's place is kept for the next Connect. */
static volatile int g_hud_look = 0;
static int g_hud_nav_pid = 0; static unsigned long g_hud_nav_at = 0;
static unsigned char g_hud_obj[HUDR_BYTES];         /* BMW's display object as read last; the look thread's */
static int hud_peek(int fd, unsigned long at, void* to, unsigned n) {
    return lseek(fd, (long)at, 0) == (long)at ? read(fd, to, n) : -1;
}
static int hud_open_as(int pid) {
    char p[32]; unsigned n = put_str(p, 0, "/proc/"); n = put_int(p, n, pid); n = put_str(p, n, "/as"); p[n] = 0;
    return open(p, 0 /* O_RDONLY */);
}
/* The state BMW's navigation keeps of the display, +2812 on: areas, what is on show, its error counters. Numbers only. */
static void hud_state_log(const char* when, const unsigned char* o) {
    for (int at = 2812; at < HUDR_STATE_END; at += 96) {
        char t[400]; unsigned n = put_str(t, 0, "hud: BMW's state "); n = put_str(t, n, when); n = put_str(t, n, " +"); n = put_int(t, n, at); t[n++] = ':';
        int any = 0;
        for (int k = at; k < at + 96 && k + 4 <= HUDR_STATE_END; k += 4) { unsigned v = hud_word(o + k); t[n++] = ' '; if (v < 100000) n = put_int(t, n, (int)v); else n = put_hex(t, n, v); any |= v != 0; }
        t[n] = 0; if (any) clog(t);
    }
}
static void hud_areas_log(const char* what, const HudAreas* a) {
    char t[240]; unsigned n = put_str(t, 0, "hud: "); n = put_str(t, n, what);
    n = put_str(t, n, " frame="); n = put_int(t, n, a->area); n = put_str(t, n, " arrow="); n = put_int(t, n, a->a);
    n = put_str(t, n, "/"); n = put_int(t, n, a->b); n = put_str(t, n, " distance="); n = put_int(t, n, a->dist);
    n = put_str(t, n, " unit="); n = put_int(t, n, a->unit); n = put_str(t, n, " street="); n = put_int(t, n, a->street);
    n = put_str(t, n, " bar="); n = put_int(t, n, a->bar); n = put_str(t, n, " other="); n = put_int(t, n, a->other);
    n = put_str(t, n, " colour="); n = put_int(t, n, a->colour); n = put_str(t, n, " middle="); n = put_int(t, n, a->cx);
    n = put_str(t, n, ","); n = put_int(t, n, a->cy); n = put_str(t, n, " half="); n = put_int(t, n, a->half); t[n] = 0; clog(t);
}
/* What an object that has the renderer's three vtable pointers is worth: 0 no areas in it, 1 areas, 2 areas and the
 * display's address. */
static int hud_judge(int fd, const unsigned char* o, HudAreas* a, HudAddress* bmw, unsigned char* size) {
    unsigned char mid[8] = {0};
    int frame = hud_frame_of(o), own = hud_areas_from(o, frame, a);
    if (!own && frame == 2) own = hud_areas_from(o, 1, a);
    if (own && o[HUDR_KIND] == 1) hud_for_e60(a);
    else if (own && hud_peek(fd, HUDD_MIDDLE, mid, 8) == 8 && hud_middle_from(mid, a) && o[HUDR_KIND] == 2) hud_square_from(size, a);
    else own = 0;                                          /* another kind of display: not read */
    HudAddress none = {0, 0, 0, 0}; *bmw = none;
    unsigned char b[HUDT_BYTES]; unsigned long to = hud_word(o + HUDR_DEVICE);
    if (to && hud_peek(fd, to + HUDT_VISIBLE, b, HUDT_BYTES) == HUDT_BYTES && (to = hud_connection_of(b)) != 0 &&
        hud_peek(fd, to, b, HUDC_BYTES) == HUDC_BYTES) hud_address_from(b, bmw);
    return !own ? 0 : bmw->known ? 2 : 1;
}
/* 1: the display's areas are known; 0: BMW's program is there, its display object not (yet); -1: another program.
 * The memory may hold more than one object with those pointers: what is left of one, or one not set up, is no use, and was
 * all that was looked at for a whole drive when it came first (car, 29 Dec 2026: found 32 s after the CIC's start, the real
 * one is made after 36 to 47 s, elsewhere). So the best of all is taken, and one without areas is not kept. */
static int hud_look_once() {
    static unsigned char block[16384], one[HUDR_BYTES]; unsigned char* o = g_hud_obj;
    static const unsigned char code[8] = {0x86, 0x2f, 0x53, 0x68, 0x96, 0x2f, 0x63, 0x69};   /* at 0x089cda2c: the program that was read */
    int fd = -1, big = 0, best = -1, seen = 0; long t0 = mono_ms(); unsigned long read_kb = 0, best_at = 0;
    HudAreas a = g_hud_at; HudAddress bmw = {0, 0, 0, 0};
    unsigned char size[8] = {0}, c[8];
    if (g_hud_nav_pid) {
        fd = hud_open_as(g_hud_nav_pid);
        int same = fd >= 0 && hud_peek(fd, 0x089cda2cUL, c, 8) == 8;
        for (int i = 0; same && i < 8; ++i) same = c[i] == code[i];
        if (!same) { if (fd >= 0) close(fd); fd = -1; g_hud_nav_pid = 0; g_hud_nav_at = 0; }
    }
    for (int pid = 2; fd < 0 && pid < 128; ++pid) {
        int f = hud_open_as(pid);
        if (f < 0) continue;
        int same = hud_peek(f, 0x089cda2cUL, c, 8) == 8;
        if (same && g_logs && ++big <= 6) {       /* a program that large, by its number: which bytes are there */
            char t[96]; unsigned n = put_str(t, 0, "hud: program "); n = put_int(t, n, pid); n = put_str(t, n, " has at 0x089cda2c ");
            n = put_hex(t, n, hud_word(c)); n = put_str(t, n, " "); n = put_hex(t, n, hud_word(c + 4)); t[n] = 0; clog(t);
        }
        for (int i = 0; i < 8; ++i) same &= c[i] == code[i];
        if (same) { fd = f; g_hud_nav_pid = pid; } else close(f);
    }
    if (fd >= 0) hud_peek(fd, HUDD_SIZE, size, 8);
    /* first where it was at the last Connect, then everywhere */
    unsigned long at = g_hud_nav_at ? g_hud_nav_at : 0x0a000000UL; int kept = g_hud_nav_at != 0;
    while (fd >= 0 && best < 2 && at < 0x14000000UL) {
        int n = hud_peek(fd, at, block, kept ? 4 : sizeof block);
        for (int i = 0; i + 4 <= n && best < 2; i += 4) {
            if (hud_word(block + i) != HUDR_VPTR || hud_peek(fd, at + i, one, HUDR_BYTES) != HUDR_BYTES || !hud_is_renderer(one)) continue;
            HudAreas x = g_hud_at; HudAddress y; int w = hud_judge(fd, one, &x, &y, size);
            if (at + i != best_at) ++seen;
            if (w <= best) continue;
            best = w; best_at = at + i; a = x; bmw = y;
            for (int k = 0; k < HUDR_BYTES; ++k) o[k] = one[k];
        }
        if (kept) { kept = 0; at = 0x0a000000UL; continue; }
        if (n < 4) { at += 4096; continue; }                   /* nothing there */
        at += n & ~3; read_kb += n >> 10;
        if (!(read_kb & 255)) { struct timespec ts = {0, 5000000}; nanosleep(&ts, 0); }
    }
    int own = best > 0;
    g_hud_nav_at = own ? best_at : 0;
    g_hud_bmw_at = bmw;
    if (g_logs) {
        static unsigned long told = 0;
        char t[260]; unsigned n = put_str(t, 0, "hud: BMW's navigation pid="); n = put_int(t, n, g_hud_nav_pid);
        n = put_str(t, n, " object="); n = put_hex(t, n, best_at); n = put_str(t, n, " kind="); n = put_int(t, n, best >= 0 ? o[HUDR_KIND] : -1);
        n = put_str(t, n, " address="); n = put_hex(t, n, bmw.device); n = put_str(t, n, " block="); n = put_int(t, n, (int)bmw.block);
        n = put_str(t, n, "."); n = put_int(t, n, (int)bmw.instance); n = put_str(t, n, " display="); n = put_int(t, n, (int)hud_word(size));
        n = put_str(t, n, "x"); n = put_int(t, n, (int)hud_word(size + 4)); n = put_str(t, n, " objects="); n = put_int(t, n, seen);
        n = put_str(t, n, " worth="); n = put_int(t, n, best); n = put_str(t, n, " ms="); n = put_int(t, n, (int)(mono_ms() - t0));
        n = put_str(t, n, " KB="); n = put_int(t, n, (int)read_kb); t[n] = 0; clog(t);
        if (best >= 0 && (own || told != best_at)) { told = best_at; hud_state_log("at Connect", o); }
        if (own) hud_areas_log("areas of this display:", &a);
    }
    if (own) { g_hud_own = a; g_hud_own_ok = 1; }
    if (fd >= 0) close(fd);
    return own ? 1 : fd >= 0 ? 0 : -1;
}
static int hud_reread(unsigned char* o) {
    int fd = g_hud_nav_pid && g_hud_nav_at ? hud_open_as(g_hud_nav_pid) : -1;
    if (fd < 0) return 0;
    int ok = hud_peek(fd, g_hud_nav_at, o, HUDR_BYTES) == HUDR_BYTES && hud_is_renderer(o);
    close(fd);
    return ok;
}
/* Does BMW's navigation believe its frame to be on? Asked when ours goes: four bytes, now. */
static int hud_frame_kept() {
    if (g_hud_at.native != 2) return 0;
    unsigned char b[4]; int on = (int)hud_word(g_hud_obj + HUDR_FRAME_ON);
    int fd = g_hud_nav_pid && g_hud_nav_at ? hud_open_as(g_hud_nav_pid) : -1;
    if (fd >= 0) {
        if (hud_peek(fd, g_hud_nav_at + HUDR_FRAME_ON, b, 4) == 4) on = (int)hud_word(b);
        close(fd);
    }
    return on == 1;
}
static void hud_nap(int s) { struct timespec ts = {s, 0}; nanosleep(&ts, 0); }
/* The CIC may still be starting: looked for again every 10 s, 30 times (the display was there 39 to
 * 70 s after the CIC's start, 23 Dec 2026). With hudinfo.on the state is written down again
 * when it changed, for 10 minutes: what BMW does when its own guidance starts. */
static void* hud_look_thread(void*) {
    int r = 0;
    for (int i = 0; i < 30 && (r = hud_look_once()) == 0; ++i) hud_nap(10);
    if (r != 1) clog(r ? "hud: off, BMW's navigation is not the program that was read" : "hud: off, the display's areas were not found in BMW's navigation");
    static unsigned char o[HUDR_BYTES];
    for (int i = 0, told = 0; r == 1 && g_hud_info && g_logs && i < 120 && told < 12; ++i) {
        hud_nap(5);
        if (!hud_reread(o)) continue;
        int same = 1;
        for (int k = 2812; k < HUDR_STATE_END; ++k) same &= o[k] == g_hud_obj[k];
        if (same) continue;
        for (int k = 0; k < HUDR_BYTES; ++k) g_hud_obj[k] = o[k];
        ++told; hud_state_log("changed", o);
    }
    g_hud_look = 2;
    return 0;
}
/* 5 s after the first commands of a Connect: did BMW's navigation see answers to ours (its error counters)? */
static void* hud_after_thread(void*) {
    static unsigned char o[HUDR_BYTES];
    if (hud_reread(o)) hud_state_log("after ours", o);
    return 0;
}
enum { HUD_BAR_TOWN = 200, HUD_BAR_ROAD = 1000, HUD_BAR_FAST = 1944 /* cm/s */ };
/* arrows-test.on: once per CIC start, after a Connect, only while the car stands and nobody guides: seven pictures of 5 s,
 * told apart by their distance (10 m, 20 m, ...), the last one with a text in the street's place. */
enum { HUD_TEST_STEPS = 7, HUD_TEST_MS = 5000 };
/* By the CIC's own position, which comes all the time while the car moves: cm/s. */
static int hud_stands(long now) { return g_pos_raw.captured && now - g_pos_raw.at_ms < 60000 && g_pos_raw.spd < 100 && g_pos_raw.spd > -100; }
static int hud_test_step(long now, struct cpl_guidance* g) {
    static const unsigned char type[HUD_TEST_STEPS] = {1, 2, 3, 29, 4, 12, 13};
    if (!g_hud_test) return 0;
    if (!hud_stands(now)) { if (g_hud_test == 2) { g_hud_test = 0; clog("hud: test ended, the car moves"); } return 0; }
    if (g_hud_test == 1) { g_hud_test = 2; g_hud_test_at = now; clog("hud: test starts"); }
    unsigned step = (unsigned)(now - g_hud_test_at) / HUD_TEST_MS;
    if (step >= HUD_TEST_STEPS) { g_hud_test = 0; clog("hud: test over"); return 0; }
    for (unsigned i = 0; i < sizeof *g; ++i) ((char*)g)[i] = 0;
    g->active = 1; g->type = type[step]; g->unit = 2; g->fresh = 1;
    g->metres = (HUD_TEST_STEPS - 1 - step) * HUD_BAR_TOWN / (HUD_TEST_STEPS - 1);        /* the bar: full to empty */
    g->distance[0] = (char)('1' + step); g->distance[1] = '0';
    if (step == HUD_TEST_STEPS - 1) copy_str(g->road, "\xd0\xa2\xd0\xb5\xd1\x81\xd1\x82 HUD", sizeof g->road);
    return 1;
}
/* The bar beside the text: comes up full at 200 m before the turn, at 1000 m from 70 km/h on, and is empty at the turn. Which
 * of the two is settled when it comes up, so it does not jump on the way. -1: no bar yet. */
static int hud_bar_now(const struct cpl_guidance* g) {
    if (!g->fresh || g->type == 11 || g_hud_bar_off) { g_hud_bar_span = 0; return -1; }
    if (g->metres > g_hud_bar_m + 30) g_hud_bar_span = 0;              /* farther than before: the next turn */
    g_hud_bar_m = g->metres;
    if (!g_hud_bar_span) {
        int span = g_pos_raw.captured && g_pos_raw.spd >= HUD_BAR_FAST ? HUD_BAR_ROAD : HUD_BAR_TOWN;
        if (g->metres > (unsigned)span) return -1;
        g_hud_bar_span = span;
    }
    return hud_bar_of((int)g->metres, g_hud_bar_span);
}
/* What is to be on the display for this maneuver goes into the queue; only what changed. */
static void hud_compose(const struct cpl_guidance* g, int kind, int deg) {
    int exit = kind == HUD_ROUND ? hud_exit(g->type) : 0, left = kind == HUD_ROUND && g->left_hand;
    if (!g_hud_shown) { hud_begin(&g_hud_q); g_hud_shown = 1; g_hud_buf = HUD_BUF_B; }
    if (kind != g_hud_kind || deg != g_hud_deg || exit != g_hud_exit || left != g_hud_left) {
        HudPicture d; hud_draw(&d, kind, deg, exit, left);
        g_hud_buf = hud_picture(&g_hud_q, g_hud_buf, &d); g_hud_kind = kind; g_hud_deg = deg; g_hud_exit = exit; g_hud_left = left;
        if (g_logs) {
            char t[120]; unsigned n = put_str(t, 0, "hud: maneuver type "); n = put_int(t, n, g->type); n = put_str(t, n, " angle (999: none) ");
            n = put_int(t, n, g->has_angle ? g->angle : 999); n = put_str(t, n, " -> picture "); n = put_int(t, n, kind);
            n = put_str(t, n, " at "); n = put_int(t, n, deg); t[n] = 0; clog(t);
        }
    }
    char s[8]; hud_distance(s, g->distance);
    if (g->type == 11 || !g->fresh) s[0] = 0;      /* "start" has no turn to count down to; else the last maneuver's distance */
    const char* u = s[0] ? hud_unit(g->unit) : "";
    if (!str_eq(s, g_hud_dist) || !str_eq(u, g_hud_unit)) {        /* both: a new distance takes the unit off the display */
        char t[12]; unsigned n = put_str(t, 0, s);
        if (g_hud_at.joined) n = put_str(t, n, u);
        t[n] = 0;
        hud_text(&g_hud_q, HUD_DIST, t); hud_text(&g_hud_q, HUD_UNIT, u);
        if (HUD_UNIT) hud_show(&g_hud_q, HUD_UNIT, 1);             /* as BMW's setDistance (0x089cbb18) */
        copy_str(g_hud_dist, s, sizeof g_hud_dist); copy_str(g_hud_unit, u, sizeof g_hud_unit);
    }
    if (g_hud_at.bar) {
        int v = hud_bar_now(g), step = v - g_hud_bar; if (step < 0) step = -step;
        if (v < 0 ? g_hud_bar >= 0 : g_hud_bar < 0 || step >= 4 || (!v && g_hud_bar)) {
            if (v >= 0) hud_bar_value(&g_hud_q, g_hud_at.bar, v);
            if ((v < 0) != (g_hud_bar < 0)) hud_show(&g_hud_q, g_hud_at.bar, v >= 0);
            g_hud_bar = v;
        }
    }
    const char* road = g_hud_street_on || g_hud_test == 2 ? g->road : "";
    if (g_hud_at.street && !str_eq(road, g_hud_street)) {          /* never logged */
        char t[65];
        hud_text_utf8(&g_hud_q, g_hud_at.street, hud_chars(road) > HUD_STREET_FITS ? hud_short_street(t, road) : road);
        copy_str(g_hud_street, road, sizeof g_hud_street);
    }
}
/* HmiMain's side of the display's channel, written down once per Connect; read only. */
static void hud_channel_log() {
    char* p = (char*)((void* (*)(int))g_hud_code[0].at)(0); int known = p && *(unsigned long*)p == g_hud_vptr;
    char t[160]; unsigned k = put_str(t, 0, "hud: channel found="); k = put_int(t, k, p != 0); k = put_str(t, k, " recognised="); k = put_int(t, k, known);
    if (known) { k = put_str(t, k, " state="); k = put_int(t, k, *(int*)(p + 88)); k = put_str(t, k, " (2 connected) link="); k = put_int(t, k, *(void**)(p + 52) != 0); }
    k = put_str(t, k, " BMW guides (-1 not known)="); k = put_int(t, k, hud_bmw()); t[k] = 0; clog(t);
}
/* 1: something was refused and it is time to send it again. */
static int hud_redo(long now) {
    if (g_hud_bad == g_hud_bad_seen || g_hud_redos >= HUD_REDO_MAX) return 0;
    if (!g_hud_redo_at) { g_hud_redo_at = now + (g_hud_redos < HUD_REDO_FAST ? HUD_REDO_MS : HUD_REDO_SLOW_MS); return 0; }
    if (now < g_hud_redo_at) return 0;
    g_hud_redo_at = 0; g_hud_bad_seen = g_hud_bad; ++g_hud_redos;
    clog_val("hud: refused, all of it again; time", g_hud_redos);
    return 1;
}
/* HMI thread, every tick. */
static void hud_tick(long now) {
    if (g_hud_info_due) { g_hud_info_due = 0; hud_channel_log(); }
    static long first_at = 0;                              /* the first command of this Connect; -1 looked at */
    if (!g_hud_ok || !g_hud_own_ok) return;
    struct cpl_guidance g;
    int busy = g_cp_busy && g_cp_busy(), want = busy && cicplay_guidance(&g), deg = 0;
    if (g_hud_test == 1 && now - g_hud_test_at > 180000) { g_hud_test = 0; clog("hud: no test, the car did not stand still or BMW guided for 3 minutes"); }
    if (want) g_hud_test = 0;                              /* the phone's route goes first */
    else if (busy && g_hud_test && (g_hud_test == 2 || !hud_bmw())) want = hud_test_step(now, &g);
    int kind = want ? hud_kind(g.type, g.has_angle, g.angle, g.left_hand, &deg) : HUD_NOTHING;
    if (kind == HUD_NOTHING) want = 0;
    if (!want && !g_hud_shown && !g_hud_q.n && !g_hud_ending) { hud_log(1); first_at = 0; return; }
    if (!g_hud_shown && !g_hud_q.n) g_hud_at = g_hud_own;
    int bmw = hud_bmw();
    if (bmw) { hud_log(bmw > 0 ? 2 : 3); hud_forget(); return; }   /* what is there is BMW's now */
    char* fn = hud_proxy();
    if (!fn) { hud_forget(); return; }
    if (!g_hud_q.n) {                                      /* the last change is out */
        if (want) {
            if (g_hud_shown && hud_redo(now)) { hud_nothing_shown(); if (g_hud_test == 2) g_hud_test_at = now; }
            g_hud_ending = 0; hud_log(0); hud_compose(&g, kind, deg);
        } else if (g_hud_shown) {
            int keep = hud_frame_kept();
            hud_end(&g_hud_q, keep); hud_nothing_shown(); hud_log(1);
            if (g_logs) clog_val("hud: the frame stays on, as BMW's navigation has it", keep);
            g_hud_ending = 1; g_hud_bad_seen = g_hud_bad; g_hud_redo_at = 0; g_hud_end_at = now;
        } else if (g_hud_ending > 2 || g_hud_redos >= HUD_REDO_MAX) g_hud_ending = 0;       /* twice more at most: the session's end waits for it */
        else if (hud_redo(now)) { hud_end(&g_hud_q, hud_frame_kept()); g_hud_end_at = now; ++g_hud_ending; }
        else if (now - g_hud_end_at >= 2000 && g_hud_bad == g_hud_bad_seen) g_hud_ending = 0;
    }
    for (int i = 0; i < HUD_PER_TICK && g_hud_q.n; ++i) {
        if (!hud_send(fn, &g_hud_q.c[g_hud_q.at])) { clog_val("hud: off, not sent, function", g_hud_q.c[g_hud_q.at].fkt); hud_forget(); g_hud_ok = 0; return; }
        g_hud_q.at = (g_hud_q.at + 1) % HUD_MAX_CMD; --g_hud_q.n;
        if (!first_at) first_at = now ? now : 1;
    }
    if (g_logs && first_at > 0 && now - first_at >= 5000) { first_at = -1; spawn(&hud_after_thread); }
    static unsigned told = 0, lines = 0; static long told_at = 0;      /* also when the display does not answer */
    if (g_logs && !g_hud_q.n && lines < 60 && now - told_at >= 2000 && g_hud_sent + g_hud_good + g_hud_bad != told) {
        told = g_hud_sent + g_hud_good + g_hud_bad; told_at = now; ++lines;
        char t[160]; unsigned n = put_str(t, 0, "hud: sent "); n = put_int(t, n, (int)g_hud_sent);
        n = put_str(t, n, " accepted "); n = put_int(t, n, (int)g_hud_good); n = put_str(t, n, " refused "); n = put_int(t, n, (int)g_hud_bad);
        n = put_str(t, n, " area kept "); n = put_int(t, n, (int)g_hud_kept); n = put_str(t, n, " lost "); n = put_int(t, n, (int)g_hud_lost);
        if (g_hud_bad) { n = put_str(t, n, " last function "); n = put_hex(t, n, g_hud_bad_fkt); n = put_str(t, n, " op "); n = put_int(t, n, (int)g_hud_bad_op); }
        t[n] = 0; clog(t);
    }
}
/* How many of a build's functions are where the table has them; *first: the first that is not. */
static int hud_build_fits(const HudBuild* b, unsigned long lo, unsigned long hi, int* first) {
    int n = 0; *first = -1;
    for (int i = 0; i < HUD_FNS; ++i) {
        const HudCode* c = &b->code[i];
        if (hud_code_in(c->at, c->bytes, lo, hi) && hud_fnv((const unsigned char*)c->at, c->bytes) == c->fnv) ++n;
        else if (*first < 0) *first = i;
    }
    return n;
}
static void hud_install(void* self) {
    int draw = file_exists(CPL_ARROWS_ON);
    g_hud_why = -1; g_hud_info = file_exists(CPL_HUDINFO_ON);
    g_hud_ok = 0;
    if (!self || (!draw && !g_hud_info)) return;
    /* HmiMain's code is between _btext and _fini: nothing outside of it is read in a build where it is elsewhere. */
    unsigned long* vt = (unsigned long*)dlsym(self, "_ZTV16CPxyHUD_Terminal");
    unsigned long* nt = (unsigned long*)dlsym(self, "_ZTVN14CPxyNavigation18CRG_GuidanceActiveE");
    unsigned long* gt = (unsigned long*)dlsym(self, "_ZTV14CSvcPlatformHB");
    unsigned long lo = (unsigned long)dlsym(self, "_btext"), hi = (unsigned long)dlsym(self, "_fini");
    if (!g_hud_build && vt && nt && gt && lo && hi > lo && hud_code_in(iba_a(0x08d1ae64UL), 4, lo, hi))
        for (unsigned i = 0; i < IBA_N(kHudBuilds) && !g_hud_build; ++i) {
            const HudBuild* b = &kHudBuilds[i]; int first, n = hud_build_fits(b, lo, hi, &first);
            int entries = (vt[11] == b->unknown_fn) + 2 * (gt[18] == b->code[9].at);
            if (n == HUD_FNS && entries == 3) g_hud_build = b;
            if (g_logs) {
                char t[160]; unsigned k = put_str(t, 0, "hud: code of "); k = put_str(t, k, b->name); k = put_str(t, k, ": "); k = put_int(t, k, n);
                k = put_str(t, k, " of 12, first other "); k = put_int(t, k, first); k = put_str(t, k, ", entries "); k = put_int(t, k, entries); t[k] = 0; clog(t);
            }
        }
    if (g_logs) {
        char t[200]; unsigned k = put_str(t, 0, "hud: vtable entries "); k = put_hex(t, k, vt ? vt[11] : 0); k = put_str(t, k, " "); k = put_hex(t, k, gt ? gt[18] : 0);
        if (gt && lo && hud_code_in(gt[18], 0x3ac, lo, hi)) { k = put_str(t, k, " gateway bytes "); k = put_hex(t, k, hud_fnv((const unsigned char*)gt[18], 0x3ac)); }
        k = put_str(t, k, g_hud_build ? " build " : " build not known"); if (g_hud_build) k = put_str(t, k, g_hud_build->name); t[k] = 0; clog(t);
    }
    if (g_hud_build) {
        g_hud_code = g_hud_build->code; g_hud_vptr = (unsigned long)(vt + 2); g_hud_nav_vptr = (unsigned long)(nt + 2);
        g_hud_info_due = g_hud_info && g_logs;             /* asked on the HMI thread */
    }
    if (draw && g_hud_build) {
        if (!g_hud_slot) { g_hud_orig = vt[11]; g_hud_slot = vt + 11; *g_hud_slot = (unsigned long)&cpl_hud_unknown; }
        if (!g_hud_gate_slot) { g_hud_gate_orig = gt[18]; g_hud_gate_slot = gt + 18; *g_hud_gate_slot = (unsigned long)&cpl_hud_gate; }
        g_hud_ok = 1;
        static int tested = 0;
        if (!tested && file_exists(CPL_ARROWS_TEST_ON)) { tested = 1; g_hud_test = 1; g_hud_test_at = mono_ms(); }
    }
    g_hud_redos = 0; g_hud_logged = 0; g_hud_street_on = file_exists(CPL_ARROWS_STREET_ON); g_hud_bar_off = file_exists(CPL_ARROWS_BAR_OFF); hud_forget();
    clog_val("hud: ready to draw", g_hud_ok);
    if ((g_hud_ok || g_hud_info) && g_hud_look != 1) { g_hud_own_ok = 0; g_hud_look = 1; if (spawn(&hud_look_thread) != 0) g_hud_look = 2; }
}
/* Session end: the phone's guidance is over (cicplay), one more tick takes the arrow away. The wrapped entries stay: answers
 * may still come, and they only count. */
static void hud_restore() { if (g_hud_shown || g_hud_q.n) hmi_post(JOB_VOICE); }
