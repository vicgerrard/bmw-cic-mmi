/* dg_moip.h: diagnosis requests from inside the CIC, through its own "MOST over IP" service.
 *
 * The service (process CicHighEceUsaSecond, thread MoipServer) listens on 127.0.0.1:10200. A client that registers as
 * diagnosis model 06/<tester> can send a KWP2000 request to a control unit's address; the CIC, the gateway between
 * K-CAN and MOST, puts it on the bus and hands the answer back. The protocol is described by josemalm32
 * (cic-plugin-framework, docs/develop/moip-api.md, car-proven there on an E90); this is an implementation of our own.
 *
 * Every frame starts with its whole length, 16 bits, big-endian. Sent:
 *   0008 06DB 0001 0002                                        version offer 1.2
 *   0004 0109                                                  device registry ready
 *   0008 0100 0506 <tester> 00                                 register model 06/<tester>
 *   len  02DB 0000 06 <model> 0050 00 00 <tester> <ecu> ...    request (FktID 0050, OpType 00 Start). The model is the
 *                                                              tester's own for units on K-CAN; units on MOST have a
 *                                                              model of their own, 06/<ecu> (to be proven in the car)
 * Received:
 *   0008 06DB <major> <minor>     version
 *   0004 03xx                     network: 04 on, 05 or 02 off
 *   len  02DB 0000 02 00 0A01 0C 00 {dev16 fb inst}...          registry, all of it (0A00: a change)
 *   ... 06 <model> 0050 0C 00 <ecu> <tester> <answer...>        answer (0C or 0D)
 *   ... 06 <tester> 0050 0A|0B                                  still working
 *   ... 06 <tester> 0050 0F|09                                  MOST error
 *
 * READ ONLY. dg_request_ok() lets exactly two requests out, byte for byte: 1A 80 (identification) and 18 02 FF FF
 * (fault list). There is no code here for any other service, and dg_send() is the only place that writes a request.
 *
 * One thread only (the worker). No call waits longer than its deadline, and all of them end within DG_SLICE_MS of
 * dg_cancel (DGPlugin.cpp) being set. The socket calls are dg_sock_* (dg_sock.h, or the test's simulated car). */
#ifndef DG_MOIP_H
#define DG_MOIP_H

enum { DG_PORT = 10200, DG_SLICE_MS = 100, DG_RX = 4096, DG_ANSWER_MAX = 1024,
       DG_SETTLE_MS = 2000,      /* after the registration, before the first request */
       DG_PENDING_MS = 5000, DG_PENDING_ALL_MS = 15000 };
enum { DG_LOST = -1, DG_CANCELLED = -2, DG_MOST_ERROR = -3, DG_REFUSED = -4,
       DG_NO_SERVICE = -5, DG_NET_OFF = -6, DG_NO_REGISTRY = -7 };   /* the last three: dg_open only */

typedef struct {
    int s;                     /* socket, -1 closed */
    unsigned tester, model;    /* registered as 06/tester; the last request went to 06/model */
    int net;                   /* -1 not said yet, 0 off, 1 on */
    int registry;              /* the whole registry has been seen */
    unsigned char models[32];  /* bit n: diagnosis model 06/n is in it */
    unsigned have, skip;       /* bytes in rx; bytes of an oversized frame still to be dropped */
    unsigned char rx[DG_RX];
} DgMoip;

static int dg_sock_open(int port, long deadline);                                /* a socket, or -1 */
static int dg_sock_send(int s, const unsigned char* b, unsigned n, long deadline); /* 1, or 0 */
static int dg_sock_recv(int s, unsigned char* b, unsigned cap, long wait_ms);    /* bytes, 0 none yet, -1 closed */
static void dg_sock_close(int s);
static long dg_now(void);                                                        /* ms, monotonic */
static void dg_log(const char* text);
static void dg_log_bytes(const char* what, unsigned addr, const unsigned char* b, unsigned n);

static long dg_left(long deadline) { return (long)((unsigned long)deadline - (unsigned long)dg_now()); }

/* The two requests this plugin can make. */
static const unsigned char kDgIdent[2] = {0x1A, 0x80};
static const unsigned char kDgFaults[4] = {0x18, 0x02, 0xFF, 0xFF};
static int dg_same(const unsigned char* a, const unsigned char* b, unsigned n) {
    while (n && *a == *b) { ++a; ++b; --n; }
    return n == 0;
}
static int dg_request_ok(const unsigned char* r, unsigned n) {
    return (n == sizeof kDgIdent && dg_same(r, kDgIdent, n)) || (n == sizeof kDgFaults && dg_same(r, kDgFaults, n));
}

static void dg_close(DgMoip* m) {
    if (m->s >= 0) dg_sock_close(m->s);
    m->s = -1;
}

/* One whole frame at the start of m->rx. Its length, 0 none before the deadline, DG_LOST, DG_CANCELLED. The frame stays
 * there until dg_drop. */
static int dg_frame(DgMoip* m, long deadline) {
    for (;;) {
        if (m->skip) {
            unsigned k = m->skip < m->have ? m->skip : m->have, i;
            for (i = k; i < m->have; ++i) m->rx[i - k] = m->rx[i];
            m->have -= k; m->skip -= k;
        }
        if (!m->skip && m->have >= 2) {
            unsigned len = ((unsigned)m->rx[0] << 8) | m->rx[1];
            if (len < 4) { dg_log("moip: a frame shorter than its head, connection dropped"); return DG_LOST; }
            if (len > sizeof m->rx) { m->skip = len; continue; }
            if (m->have >= len) return (int)len;
        }
        if (dg_cancel) return DG_CANCELLED;
        long left = dg_left(deadline);
        if (left <= 0) return 0;
        int r = dg_sock_recv(m->s, m->rx + m->have, sizeof m->rx - m->have, left < DG_SLICE_MS ? left : DG_SLICE_MS);
        if (r < 0) return DG_LOST;
        m->have += (unsigned)r;
    }
}
static void dg_drop(DgMoip* m, unsigned len) {
    unsigned i;
    for (i = len; i < m->have; ++i) m->rx[i - len] = m->rx[i];
    m->have -= len;
}

/* What a frame is. DG_F_ANSWER and _ERROR and _BUSY only for function 0050 of our own model or the one asked. */
enum { DG_F_OTHER, DG_F_ANSWER, DG_F_ERROR, DG_F_BUSY };
static int dg_look(DgMoip* m, unsigned len) {
    const unsigned char* b = m->rx;
    unsigned i;
    if (b[2] == 0x03 && len == 4) {
        if (b[3] == 0x04) m->net = 1;
        else if (b[3] == 0x05 || b[3] == 0x02) m->net = 0;
        return DG_F_OTHER;
    }
    if (b[2] != 0x02 || b[3] != 0xDB || len < 12) return DG_F_OTHER;
    if (b[6] == 0x02 && b[8] == 0x0A && b[9] == 0x01 && b[10] == 0x0C) {   /* the whole registry */
        for (i = 0; i < sizeof m->models; ++i) m->models[i] = 0;
        for (i = 12; i + 4 <= len; i += 4)
            if (b[i + 2] == 0x06) m->models[b[i + 3] >> 3] |= (unsigned char)(1u << (b[i + 3] & 7));
        m->registry = 1;
        return DG_F_OTHER;
    }
    if (b[6] == 0x06 && (b[7] == m->tester || b[7] == m->model) && b[8] == 0x00 && b[9] == 0x50) {
        if ((b[10] == 0x0C || b[10] == 0x0D) && len > 14) return DG_F_ANSWER;
        if (b[10] == 0x0F || b[10] == 0x09) return DG_F_ERROR;
        if (b[10] == 0x0A || b[10] == 0x0B) return DG_F_BUSY;
    }
    return DG_F_OTHER;
}

/* Connect and register as 06/<tester>. 0, or DG_NO_SERVICE (nothing listens), DG_NET_OFF, DG_NO_REGISTRY, DG_LOST,
 * DG_CANCELLED. Takes DG_SETTLE_MS and a little more when all is well. */
static int dg_open(DgMoip* m, unsigned tester, long wait_ms) {
    static const unsigned char hello[] = {0x00, 0x08, 0x06, 0xDB, 0x00, 0x01, 0x00, 0x02, 0x00, 0x04, 0x01, 0x09};
    unsigned char reg[8] = {0x00, 0x08, 0x01, 0x00, 0x05, 0x06, 0x00, 0x00};
    long deadline = dg_now() + wait_ms;
    unsigned i;
    int n;
    m->tester = m->model = tester; m->net = -1; m->registry = 0; m->have = m->skip = 0;
    for (i = 0; i < sizeof m->models; ++i) m->models[i] = 0;
    m->s = dg_sock_open(DG_PORT, deadline);
    if (m->s < 0) return dg_cancel ? DG_CANCELLED : DG_NO_SERVICE;
    if (!dg_sock_send(m->s, hello, sizeof hello, deadline)) { dg_close(m); return DG_LOST; }
    while (!(m->net == 1 && m->registry)) {
        n = dg_frame(m, deadline);
        if (n <= 0) { dg_close(m); return n ? n : m->net != 1 ? DG_NET_OFF : DG_NO_REGISTRY; }
        dg_look(m, (unsigned)n);
        dg_drop(m, (unsigned)n);
    }
    reg[6] = (unsigned char)tester;
    if (!dg_sock_send(m->s, reg, sizeof reg, deadline)) { dg_close(m); return DG_LOST; }
    deadline = dg_now() + DG_SETTLE_MS;
    while ((n = dg_frame(m, deadline)) > 0) { dg_look(m, (unsigned)n); dg_drop(m, (unsigned)n); }
    if (n < 0) { dg_close(m); return n; }
    if (m->net == 0) { dg_close(m); return DG_NET_OFF; }
    return 0;
}
static int dg_has_model(const DgMoip* m, unsigned tester) { return (m->models[tester >> 3] >> (tester & 7)) & 1; }

/* The only place a request leaves by. */
static int dg_send(DgMoip* m, unsigned model, unsigned ecu, const unsigned char* req, unsigned n) {
    unsigned char b[14 + sizeof kDgFaults];
    unsigned i, len = 14 + n;
    if (!dg_request_ok(req, n) || ecu > 0xFF || ecu == m->tester || (model != m->tester && model != ecu)) return 0;
    m->model = model;
    b[0] = (unsigned char)(len >> 8); b[1] = (unsigned char)len; b[2] = 0x02; b[3] = 0xDB; b[4] = 0; b[5] = 0;
    b[6] = 0x06; b[7] = (unsigned char)model; b[8] = 0x00; b[9] = 0x50; b[10] = 0x00; b[11] = 0x00;
    b[12] = (unsigned char)m->tester; b[13] = (unsigned char)ecu;
    for (i = 0; i < n; ++i) b[14 + i] = req[i];
    return dg_sock_send(m->s, b, len, dg_now() + 1000);
}

/* Ask one control unit, through model (the tester's, or the unit's own). Its answer (positive, or 7F xx nrc) goes to out: returns its length, 0 no answer in time,
 * DG_LOST, DG_CANCELLED, DG_MOST_ERROR (this request only), DG_REFUSED (not one of the two). An answer longer than cap
 * is cut to it. Late answers to earlier requests, of other units, are passed over. */
static int dg_ask(DgMoip* m, unsigned model, unsigned ecu, const unsigned char* req, unsigned n, unsigned char* out, unsigned cap,
                  long wait_ms) {
    if (!dg_request_ok(req, n)) return DG_REFUSED;
    if (!dg_send(m, model, ecu, req, n)) return DG_LOST;
    long deadline = dg_now() + wait_ms, last = dg_now() + DG_PENDING_ALL_MS;
    for (;;) {
        int len = dg_frame(m, deadline);
        if (len <= 0) return len;
        int what = dg_look(m, (unsigned)len);
        const unsigned char* p = m->rx + 14;
        unsigned k = (unsigned)len - 14, i;
        int r = 0;
        if (what == DG_F_ERROR) { r = DG_MOST_ERROR; dg_log_bytes("most error", ecu, m->rx, (unsigned)len < 24 ? (unsigned)len : 24); }
        else if (what == DG_F_OTHER && model != m->tester && m->rx[2] == 0x02 && len > 11 && m->rx[6] == 0x06)
            dg_log_bytes("model frame", ecu, m->rx, (unsigned)len < 40 ? (unsigned)len : 40);   /* to learn from */
        else if (what == DG_F_ANSWER && m->rx[12] == ecu && m->rx[13] == m->tester) {
            if (k == 3 && p[0] == 0x7F && p[1] == req[0] && p[2] == 0x78) {   /* "wait, still working" */
                deadline = dg_now() + DG_PENDING_MS;
                if ((long)((unsigned long)deadline - (unsigned long)last) > 0) deadline = last;
            } else if (p[0] == (unsigned char)(req[0] + 0x40) || (k >= 3 && p[0] == 0x7F && p[1] == req[0])) {
                r = (int)(k < cap ? k : cap);
                for (i = 0; i < (unsigned)r; ++i) out[i] = p[i];
            }
        }
        dg_drop(m, (unsigned)len);
        if (r) return r;
        if (m->net == 0) return DG_LOST;
    }
}

#endif
