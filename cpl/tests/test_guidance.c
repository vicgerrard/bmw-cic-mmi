/* Host test of src/iap2/iap2_guidance.c; run with cpl/tests/run.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iap2/iap2_guidance.h"
#include "iap2/iap2_messages.h"
#include "iap2/iap2_wire.h"

static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static struct guidance g;
static struct guidance_view v;

static int send(uint16_t id, struct iap2_buf *b, long long now)
{
    int r = guidance_message(&g, id, b->data, b->len, now);
    iap2_buf_free(b);
    return r;
}

/* state / index < 0: left out; index -2: an empty list */
static int route(int state, int index, long distance, const char *road, long long now)
{
    struct iap2_buf b;
    iap2_buf_init(&b);
    if (state >= 0) iap2_put_u8(&b, 1, (uint8_t)state);
    if (road) iap2_put_string(&b, 3, road);
    if (distance >= 0) iap2_put_u32(&b, 10, (uint32_t)distance);
    if (index == -2) iap2_put_void(&b, 13);
    if (index >= 0) { uint16_t l[2]; l[0] = (uint16_t)index; l[1] = (uint16_t)(index + 1); iap2_put_u16_list(&b, 13, l, 2); }
    return send(0x5201, &b, now);
}

static long long maneuver_at;
static int maneuver(int index, int type, const char *road, int side)
{
    struct iap2_buf b;
    iap2_buf_init(&b);
    iap2_put_u16(&b, 0, 42);
    iap2_put_u16(&b, 1, (uint16_t)index);
    iap2_put_u8(&b, 3, (uint8_t)type);
    if (road) iap2_put_string(&b, 4, road);
    iap2_put_u8(&b, 8, (uint8_t)side);
    return send(0x5202, &b, maneuver_at);
}

static void turn(int type, int side, enum guidance_turn want, int exit)
{
    guidance_init(&g);
    maneuver(0, type, "", side);
    route(1, 0, 100, NULL, 0);
    CHECK(guidance_current(&g, 0, &v) && v.turn == want && v.roundabout_exit == exit);
}

/* a route update with the phone's distance text (11) and units (12); index < 0, distance < 0: left out */
static int route_text(int index, long distance, const char *text, int units)
{
    struct iap2_buf b;
    iap2_buf_init(&b);
    if (distance >= 0) iap2_put_u32(&b, 10, (uint32_t)distance);
    if (text) iap2_put_string(&b, 11, text);
    if (units >= 0) iap2_put_u8(&b, 12, (uint8_t)units);
    if (index >= 0) { uint16_t l[2]; l[0] = (uint16_t)index; l[1] = (uint16_t)(index + 1); iap2_put_u16_list(&b, 13, l, 2); }
    return send(0x5201, &b, 0);
}

static void distances(void)
{
    guidance_init(&g);
    maneuver(0, 1, "", 0);
    maneuver(1, 2, "", 0);
    route(1, 0, 480, NULL, 0);
    CHECK(guidance_current(&g, 0, &v) && v.distance_fresh && v.distance_m == 480 && !v.distance_text[0] && v.distance_units == -1);
    /* the next turn arrives without its distance: the old one is not its own */
    route_text(1, -1, NULL, -1);
    CHECK(guidance_current(&g, 0, &v) && v.index == 1 && !v.distance_fresh && v.distance_m == 480);
    /* its distance comes: with the phone's own text */
    route_text(-1, 300, "0.2", 1);
    CHECK(guidance_current(&g, 0, &v) && v.distance_fresh && v.distance_m == 300 && !strcmp(v.distance_text, "0.2") && v.distance_units == 1);
    /* a new turn with its distance in the same message */
    maneuver(2, 1, "", 0);
    route_text(2, 90, "300", 4);
    CHECK(guidance_current(&g, 0, &v) && v.index == 2 && v.distance_fresh && !strcmp(v.distance_text, "300") && v.distance_units == 4);
    /* the same index again without a distance stays fresh */
    route_text(2, -1, NULL, -1);
    CHECK(guidance_current(&g, 0, &v) && v.distance_fresh);
    /* the text alone counts as its distance; units out of range: none; a long text is cut */
    maneuver(3, 2, "", 0);
    route_text(3, -1, "12345678901234567890", 9);
    CHECK(guidance_current(&g, 0, &v) && v.distance_fresh && strlen(v.distance_text) == GUIDANCE_DIST_TEXT - 1 && v.distance_units == -1);
}

/* The way out's angle, and what the log may say about a message: numbers and lengths, never a text. */
static void angles_and_log(void)
{
    static const char road[] = "\xd0\xa3\xd0\xbb\xd0\xb8\xd1\x86\xd0\xb0";
    struct iap2_buf b;
    char f[256], small[20];
    unsigned n;
    guidance_init(&g);
    iap2_buf_init(&b);
    iap2_put_u16(&b, 0, 42); iap2_put_u16(&b, 1, 7); iap2_put_u8(&b, 3, 1); iap2_put_string(&b, 4, road);
    iap2_put_u16(&b, 11, (uint16_t)-90);
    CHECK(guidance_fields(b.data, b.len, f, sizeof(f)) == (1u << 0 | 1u << 1 | 1u << 3 | 1u << 4 | 1u << 11));
    CHECK(!strcmp(f, "0:2 1:2 3:1 4:11 11:2") && !strstr(f, road));
    guidance_fields(b.data, b.len, small, sizeof(small));
    guidance_shape(b.data, b.len, 4, f, sizeof(f)); CHECK(!strcmp(f, "zzzzz"));
    guidance_shape(b.data, b.len, 2, f, sizeof(f)); CHECK(!f[0]);
    {
        struct iap2_buf t; char q[8];
        iap2_buf_init(&t); iap2_put_string(&t, 2, "then 120 m, A7"); guidance_shape(t.data, t.len, 2, f, sizeof(f));
        CHECK(!strcmp(f, "aaaa 999 a, a9")); guidance_shape(t.data, t.len, 2, q, sizeof(q)); CHECK(!strcmp(q, "aaaa 99"));
        t.len = 0;
    }
    CHECK(strlen(small) < sizeof(small));
    CHECK(send(0x5202, &b, 0));
    route(1, 7, 100, NULL, 0);
    CHECK(guidance_current(&g, 0, &v) && v.has_angle && v.angle == -90 && !strcmp(v.road, road));
    maneuver(8, 2, "", 0); route(1, 8, 100, NULL, 0);
    CHECK(guidance_current(&g, 0, &v) && !v.has_angle);
    iap2_buf_init(&b); iap2_put_string(&b, 19, "Yandex Navigator");
    CHECK(!strcmp(guidance_source(b.data, b.len, &n), "Yandex Navigator") && n == 16); iap2_buf_free(&b);
    iap2_buf_init(&b); iap2_put_string(&b, 19, "My own app");
    CHECK(!strcmp(guidance_source(b.data, b.len, &n), "other") && n == 10); iap2_buf_free(&b);
    CHECK(!strcmp(guidance_source((const uint8_t *)"", 0, &n), "") && n == 0);
    CHECK(guidance_fields((const uint8_t *)"\0\x9", 2, f, sizeof(f)) == 0 && !f[0]);
}

/* Yandex Navigator: no parameter 4, the street in 2. Parameter 4 goes first where both are; without either the current
 * road is given, but not as the next one. */
static void street(void)
{
    struct iap2_buf b;
    int with4;
    for (with4 = 0; with4 < 3; with4++) {
        guidance_init(&g);
        iap2_buf_init(&b);
        iap2_put_u16(&b, 0, 42); iap2_put_u16(&b, 1, 3);
        if (with4 < 2) iap2_put_string(&b, 2, "Primernaya St");
        iap2_put_u8(&b, 3, 2);
        if (with4 == 1) iap2_put_string(&b, 4, "Oak Ave");
        CHECK(send(0x5202, &b, 0));
        route(1, 3, 40, "Main St", 0);
        CHECK(guidance_current(&g, 0, &v) && v.road_is_next == (with4 < 2));
        CHECK(!strcmp(v.road, with4 == 0 ? "Primernaya St" : with4 == 1 ? "Oak Ave" : "Main St"));
    }
}

/* The identification's route guidance component (30): a size for every text, or as before. */
static void component(void)
{
    static const struct iap2_wired_config zero;
    struct iap2_wired_config c = zero;
    int pass;
    c.name = c.model = c.manufacturer = c.serial = c.firmware_version = c.hardware_version = c.language = c.ea_protocol = "x";
    for (pass = 0; pass < 2; pass++) {
        struct iap2_buf b;
        struct iap2_param group, p;
        uint16_t n = 0;
        iap2_long_texts = !pass;
        iap2_buf_init(&b);
        iap2_build_identification_wired(&b, &c, 0);
        CHECK(!b.failed && iap2_params_validate(b.data, b.len) == 0);
        CHECK(iap2_param_find(b.data, b.len, 30, &group) == 1 && iap2_params_validate(group.data, group.len) == 0);
        CHECK(iap2_param_find(group.data, group.len, 5, &p) == !pass && (pass || (iap2_param_u16(&p, &n) == 0 && n == 256)));
        CHECK(iap2_param_find(group.data, group.len, 3, &p) == !pass);
        CHECK(iap2_param_find(group.data, group.len, 4, &p) == 1 && iap2_param_u16(&p, &n) == 0 && n == (pass ? 64 : 256));
        CHECK(iap2_param_find(group.data, group.len, 6, &p) == 1 && iap2_param_u16(&p, &n) == 0 && n == 8);
        iap2_buf_free(&b);
    }
    iap2_long_texts = 1;
}

/* The order the messages of a drive really came in (lengths of a log, 21 Dec 2026): a burst of partial updates, a maneuver
 * whose details come after its number, then the same full update 20 to 40 times a second. */
static void drive(void)
{
    int i, m, shown = 0;
    guidance_init(&g);
    route(1, -1, -1, NULL, 0); route_text(-1, 1500, "1,5", 0);
    route(1, 0, 1500, NULL, 10);
    CHECK(!guidance_current(&g, 10, &v));                   /* its 0x5202 is still on the way */
    maneuver(0, 1, "A", 0); maneuver(1, 2, "B", 0);
    for (m = 0; m < 2; m++)
        for (i = 0; i < 3000; i++) {
            route(1, m, 1500 - i / 2, NULL, 20 + (m * 3000 + i) * 30);
            shown += guidance_current(&g, 20 + (m * 3000 + i) * 30, &v) && v.index == m && v.distance_m == (uint32_t)(1500 - i / 2);
        }
    CHECK(shown == 6000);
    route(0, -1, -1, NULL, 200000);
    CHECK(!guidance_current(&g, 200000, &v));
}

/* A maneuver whose number the phone does not give (car, 25 Dec 2026): set, taken back, set again, then only distances. */
static void unnumbered(void)
{
    int i;
    guidance_init(&g);
    maneuver_at = 1000; maneuver(0, 2, "A", 0);
    route(1, 0, -1, NULL, 1001);
    CHECK(guidance_current(&g, 1001, &v) && v.index == 0 && !g.guessed);
    route(0, -1, -1, NULL, 1002);                           /* taken back */
    CHECK(!guidance_current(&g, 1002, &v));
    route(1, -1, -1, NULL, 1003);
    maneuver_at = 1005; maneuver(0, 2, "A", 0);
    route(1, -1, 900, NULL, 1017);
    CHECK(!guidance_current(&g, 1017, &v));                 /* its number may still come */
    route(1, -1, 899, NULL, 2004);
    CHECK(!guidance_current(&g, 2004, &v));
    for (i = 0; i < 200; i++) route(1, -1, 890 - i, NULL, 2005 + i * 50);
    CHECK(guidance_current(&g, 11955, &v) && g.guessed && v.index == 0 && v.turn == GUIDANCE_TURN_RIGHT);
    CHECK(v.distance_m == 691 && v.distance_fresh && !strcmp(v.road, "A"));
    maneuver_at = 12000; maneuver(1, 1, "B", 0);            /* the next one, without a number too */
    route(1, -1, 500, NULL, 12001);
    CHECK(guidance_current(&g, 12001, &v) && v.index == 1 && v.turn == GUIDANCE_TURN_LEFT && v.distance_m == 500);
    maneuver_at = 13000; maneuver(2, 2, "C", 0);            /* a number: from here on the list counts */
    route(1, 1, 400, NULL, 13001);
    CHECK(guidance_current(&g, 13001, &v) && !g.guessed && v.index == 1);
    route(1, -1, 399, NULL, 15000);
    CHECK(guidance_current(&g, 15000, &v) && v.index == 1 && v.distance_m == 399);
    /* the list is emptied on the way; the same maneuver comes again, then distances with the empty list or without one */
    for (i = -2; i <= -1; i++) {
        guidance_init(&g);
        maneuver_at = 0; maneuver(8, 4, "D", 0); route(1, 8, 300, NULL, 0);
        route(1, -2, 290, NULL, 1000);
        CHECK(guidance_current(&g, 1000, &v) && v.index == 8 && v.distance_m == 300);
        route(1, -2, 280, NULL, 3999);
        CHECK(guidance_current(&g, 3999, &v) && !guidance_current(&g, 4000, &v));   /* none came: as before */
        maneuver_at = 4100; maneuver(9, 4, "E", 0);
        route(1, i, 270, NULL, 5099);
        CHECK(!guidance_current(&g, 5099, &v));
        route(1, i, 260, NULL, 5100);
        CHECK(guidance_current(&g, 5100, &v) && v.index == 9 && v.distance_m == 260);
        route(1, i, 100, NULL, 20000);
        CHECK(guidance_current(&g, 20000, &v) && v.index == 9 && v.distance_m == 100);
        route(1, 10, 900, NULL, 20050);
        CHECK(!guidance_current(&g, 20050, &v));            /* number 10 has not come yet */
        maneuver_at = 20051; maneuver(10, 1, "F", 0);
        CHECK(guidance_current(&g, 20051, &v) && v.index == 10 && v.distance_m == 900);
    }
    /* the new maneuver just before the empty list */
    guidance_init(&g);
    maneuver_at = 0; maneuver(3, 1, "G", 0); route(1, 3, 300, NULL, 0);
    maneuver_at = 5000; maneuver(4, 2, "H", 0); route(1, -2, 700, NULL, 5001);
    CHECK(guidance_current(&g, 5001, &v) && v.index == 3);
    route(1, -2, 690, NULL, 6000);
    CHECK(guidance_current(&g, 6000, &v) && v.index == 4 && v.distance_m == 690);
    /* no distance, no guess; and none after the route's end */
    guidance_init(&g);
    maneuver_at = 0; maneuver(0, 1, "A", 0);
    route(1, -1, -1, NULL, 9000);
    CHECK(!guidance_current(&g, 9000, &v));
    route(0, -1, 50, NULL, 9001); route(1, -1, 50, NULL, 19000);
    CHECK(!guidance_current(&g, 19000, &v));
    maneuver_at = 0;
}

/* guidance_watch: when the phone is asked again. The states are those of real starts (car, 25 to 28 Dec 2026). */
static struct guidance_watch w;
static long long asked[80];
static int asks, stops, refuse;
/* st 10: "no route" with the app's name, as when the app ends it; 0: alone */
static void state(int st, long long now)
{
    struct iap2_buf b;
    iap2_buf_init(&b);
    iap2_put_u16(&b, 0, 42);
    iap2_put_u8(&b, 1, (uint8_t)(st % 10));
    if (st) iap2_put_u8(&b, 15, 1);
    guidance_watch_message(&w, 0x5201, b.data, b.len, now);
    iap2_buf_free(&b);
}
/* the worker, twice a second */
static void watch(long long from, long long to)
{
    long long t;
    for (t = from; t < to; t += 500) {
        enum guidance_ask a = guidance_watch_due(&w, t);
        if (a == GUIDANCE_ASK_NOTHING) continue;
        guidance_watch_sent(&w, a, !refuse, t);
        if (refuse) { refuse--; continue; }
        if (a == GUIDANCE_ASK_STOP) stops++;
        else if (asks < 80) asked[asks++] = t;
    }
}
static void fresh(void) { guidance_watch_init(&w); asks = stops = refuse = 0; }
static void start(long long t, int dies)
{
    static const int s[] = {0, 3, 10, 3, 3, 3, 6, 1, 1, 10, 0, 1, 1};
    int i;
    for (i = 0; i < 13; i++) state(s[i], t + i * 10);
    if (dies) state(0, t + 144);
}
static void again(void)
{
    long long t;
    fresh();                                                /* no route at all */
    watch(100000, 200000);
    CHECK(!asks && !stops);
    state(0, 200000); watch(200000, 300000);
    CHECK(!asks && !stops);
    fresh(); start(126780, 0);                              /* a good start, a drive, its end */
    for (t = 126950; t < 900000; t += 500) { state(1, t); watch(t, t + 500); }
    state(10, t); state(0, t); state(0, t + 5); watch(t, t + 200000);
    CHECK(!asks && !stops);
    fresh(); start(262734, 0);                              /* cut 5 s after the start, and on a long drive */
    for (t = 262900; t < 267689; t += 50) { state(1, t); watch(t, t + 50); }
    CHECK(!asks && !stops);
    state(0, 267689); watch(267689, 271000);
    CHECK(asks == 1 && stops == 1 && w.lost == 1);
    fresh(); start(1000, 0);
    for (t = 1200; t < 900000; t += 500) state(1, t);
    state(0, t); watch(t, t + 4000);
    CHECK(asks == 1 && stops == 1);
    fresh(); start(1000, 0); state(1, 1200); state(0, 1300);    /* cut, but the app sets its route again at once */
    for (t = 2500; t < 30000; t += 50) { state(1, t); watch(t, t + 50); }
    CHECK(!asks && !stops);
    fresh(); start(1000, 0); state(10, 1200); state(0, 1200); watch(1200, 90000);   /* ended by the driver at once */
    CHECK(!asks && !stops);
    fresh(); start(1000, 0);                                /* the longest pause seen */
    for (t = 1200; t < 20000; t += 50) state(1, t);
    watch(20000, 28800); state(1, 28800); watch(28800, 30000);
    CHECK(!asks && !stops);
    fresh(); start(126780, 1); watch(126924, 2543000);      /* 28 Dec: dead 144 ms after the start, no answer at all */
    CHECK(asks == GUIDANCE_ASKS && stops == GUIDANCE_ASKS / 2);
    CHECK(asked[0] >= 128924 && asked[0] < 130500 && asked[1] >= asked[0] + 8000 && asked[1] < asked[0] + 9000);
    CHECK(asked[2] >= asked[1] + 20000 && asked[7] < 126780 + 400000);
    fresh(); start(1000, 1); watch(1200, 5000);             /* the first ask helps */
    CHECK(asks == 1 && stops == 1);
    for (t = 5000; t < 60000; t += 50) state(1, t);
    watch(60000, 65000);
    CHECK(asks == 1 && !w.lost && !w.asks);
    state(10, 65000); state(0, 65000); watch(65000, 200000);
    CHECK(asks == 1);
    fresh(); start(1000, 1); watch(1200, 5000);             /* the answer is "no route": asked on */
    state(0, 5000); watch(5000, 13500);
    CHECK(asks == 2 && stops == 1);
    fresh(); start(1000, 1); watch(1200, 50000);            /* the driver starts the route again and it dies again */
    t = asks; start(100000, 1); watch(100144, 103500);
    CHECK(asks == t + 1);
    fresh(); start(1000, 1); refuse = 3; watch(1200, 9000); /* not sent: again, and never left at the stop */
    CHECK(asks == 1 && stops == 1 && !w.stopped);
    fresh(); start(1000, 1); watch(1200, 3700);
    if (stops == 1 && !asks) { refuse = 4; start(3700, 0); state(1, 3900); watch(4200, 12000); }
    CHECK(stops == 1 && asks == 1 && !w.stopped);
    fresh(); start(1000, 0);                                /* silence on the way */
    for (t = 1200; t < 40000; t += 50) state(1, t);
    watch(40000, 51500);
    CHECK(!asks && !stops);
    watch(51500, 54000);
    CHECK(asks == 1 && stops == 1 && w.lost == 2);
    state(1, 54000); watch(54000, 60000);
    CHECK(asks == 1 && !w.lost);
    fresh(); start(1000, 0); state(2, 1200); watch(1200, 90000);    /* arrived at once */
    CHECK(!asks && !stops);
    fresh(); start(1000, 1); watch(1200, 5000); state(2, 5000); watch(5000, 200000);    /* arrived after an ask */
    CHECK(asks == 1);
    fresh();                                                /* a phone that fails every time is not asked for ever */
    for (t = 1000; t < 4000000; t += 20000) { start(t, 1); watch(t + 200, t + 20000); }
    CHECK(asks == GUIDANCE_ASKS_ALL);
}

int main(void)
{
    int i;
    distances();
    angles_and_log();
    street();
    component();
    unnumbered();
    again();
    drive();
    /* a drive */
    guidance_init(&g);
    CHECK(!guidance_current(&g, 0, &v));
    CHECK(route(1, 0, 800, "Main St", 1000));
    CHECK(!guidance_current(&g, 1000, &v));                 /* details not here yet */
    CHECK(maneuver(0, 2, "Oak Ave", 0) && maneuver(1, 1, "", 0));
    CHECK(guidance_current(&g, 1000, &v) && v.turn == GUIDANCE_TURN_RIGHT && v.distance_m == 800);
    CHECK(!strcmp(v.road, "Oak Ave"));
    CHECK(route(-1, -1, 250, NULL, 2000));                  /* distance alone */
    CHECK(guidance_current(&g, 2000, &v) && v.index == 0 && v.distance_m == 250);
    CHECK(route(1, 1, 1200, NULL, 3000));
    CHECK(guidance_current(&g, 3000, &v) && v.turn == GUIDANCE_TURN_LEFT && v.distance_m == 1200);
    CHECK(!strcmp(v.road, "Main St"));                      /* falls back to the current road */
    /* empty list: kept for 3 s, its distance ignored, repeats do not extend it */
    route(1, -2, 7, NULL, 4000);
    CHECK(guidance_current(&g, 4000, &v) && v.distance_m == 1200);
    route(1, -2, -1, NULL, 6000);
    CHECK(guidance_current(&g, 6999, &v) && !guidance_current(&g, 7000, &v));
    route(1, 1, 900, NULL, 7500);
    CHECK(guidance_current(&g, 7500, &v) && v.distance_m == 900);
    /* silence */
    CHECK(guidance_current(&g, 37499, &v) && !guidance_current(&g, 37500, &v));
    /* arrived, cancelled */
    for (i = 0; i <= 2; i += 2) {
        maneuver(5, 1, "X", 0); route(1, 5, 10, NULL, 0);
        CHECK(guidance_current(&g, 0, &v));
        route(i, -1, -1, NULL, 1);
        CHECK(!guidance_current(&g, 1, &v));
    }
    /* a long route never evicts the maneuver shown */
    guidance_init(&g);
    maneuver(0, 1, "A", 0); route(1, 0, 10, NULL, 0);
    for (i = 1; i < 200; i++) maneuver(i, 2, "B", 0);
    CHECK(guidance_current(&g, 0, &v) && v.index == 0 && !strcmp(v.road, "A"));
    route(1, 199, 10, NULL, 0);
    CHECK(guidance_current(&g, 0, &v) && v.index == 199);
    /* turns */
    turn(1, 0, GUIDANCE_TURN_LEFT, 0); turn(2, 0, GUIDANCE_TURN_RIGHT, 0);
    turn(47, 0, GUIDANCE_TURN_SHARP_LEFT, 0); turn(48, 0, GUIDANCE_TURN_SHARP_RIGHT, 0);
    turn(49, 0, GUIDANCE_TURN_SLIGHT_LEFT, 0); turn(50, 0, GUIDANCE_TURN_SLIGHT_RIGHT, 0);
    turn(4, 0, GUIDANCE_TURN_U_LEFT, 0); turn(4, 1, GUIDANCE_TURN_U_RIGHT, 0);
    turn(28, 0, GUIDANCE_TURN_ROUNDABOUT, 1); turn(46, 0, GUIDANCE_TURN_ROUNDABOUT, 19);
    turn(12, 0, GUIDANCE_TURN_DESTINATION, 0); turn(3, 0, GUIDANCE_TURN_STRAIGHT, 0);
    turn(200, 0, GUIDANCE_TURN_NONE, 0);
    /* a name too long is cut between characters: 63 a + a two-byte e-acute */
    {
        char name[80];
        memset(name, 'a', 63); strcpy(name + 63, "\xc3\xa9zz");
        guidance_init(&g); maneuver(0, 1, name, 0); route(1, 0, 1, NULL, 0);
        CHECK(guidance_current(&g, 0, &v) && strlen(v.road) == 63);
    }
    /* lanes: the message DiPlay recorded in a car (three lanes, take the third, to the right) */
    {
        static const uint8_t rec[] = {
            0,6,0,0,0,42, 0,6,0,1,0,0,
            0,21,0,2, 0,6,0,0,0,0, 0,5,0,1,0, 0,6,0,2,0xff,0xa6,
            0,21,0,2, 0,6,0,0,0,1, 0,5,0,1,0, 0,6,0,2,0,0,
            0,27,0,2, 0,6,0,0,0,2, 0,5,0,1,2, 0,6,0,2,0,0, 0,6,0,3,0,90};
        struct guidance_lane l[GUIDANCE_LANES];
        struct iap2_buf b;
        guidance_init(&g);
        CHECK(guidance_message(&g, 0x5204, rec, sizeof(rec), 0));
        CHECK(guidance_lanes(&g, 0, l) == 0);               /* no route yet */
        maneuver(0, 2, "Oak", 0); route(1, 0, 300, NULL, 0);
        CHECK(guidance_lanes(&g, 0, l) == 3);
        CHECK(l[0].index == 0 && l[0].angle == -90 && !l[0].recommended && !l[0].has_highlight);
        CHECK(l[1].index == 1 && l[1].angle == 0 && !l[1].recommended);
        CHECK(l[2].index == 2 && l[2].recommended && l[2].has_highlight && l[2].highlight == 90);
        CHECK(guidance_lanes(&g, GUIDANCE_STALE_MS, l) == 0);
        /* out of order, more than fit, one without a number */
        iap2_buf_init(&b);
        for (i = 20; i >= 0; i--) {
            size_t at = iap2_group_begin(&b, 2);
            if (i != 20) iap2_put_u16(&b, 0, (uint16_t)i);
            iap2_group_end(&b, at);
        }
        CHECK(send(0x5204, &b, 0) && guidance_lanes(&g, 0, l) == GUIDANCE_LANES);
        for (i = 1; i < GUIDANCE_LANES; i++) CHECK(l[i].index == l[i - 1].index + 1);
        CHECK(guidance_message(&g, 0x5204, rec, 0, 0) && guidance_lanes(&g, 0, l) == 0);
    }
    /* malformed and foreign messages change nothing */
    {
        static const uint8_t bad[] = {0, 9, 0, 1, 0};
        struct guidance before = g;
        CHECK(!guidance_message(&g, 0x5201, bad, sizeof(bad), 5));
        CHECK(!guidance_message(&g, 0x5204, bad, sizeof(bad), 5));
        CHECK(!guidance_message(&g, 0x5001, bad, 0, 5));
        CHECK(!memcmp(&before, &g, sizeof(g)));
    }
    /* well-formed lists with random contents (run under the sanitizers) */
    srand(1);
    for (i = 0; i < 200000; i++) {
        uint8_t junk[90];
        struct iap2_buf b;
        int n = rand() % 6, k;
        iap2_buf_init(&b);
        while (n-- > 0) {
            int len = rand() % (int)sizeof(junk);
            if (rand() % 2) len %= 5;
            for (k = 0; k < len; k++) junk[k] = (uint8_t)rand();
            iap2_put_bytes(&b, (uint16_t)(rand() % 15), junk, (size_t)len);
        }
        {
            static const uint16_t ids[] = {0x5201, 0x5202, 0x5204};
            struct guidance_lane l[GUIDANCE_LANES];
            guidance_message(&g, ids[rand() % 3], b.data, b.len, i);
            guidance_lanes(&g, i, l);
        }
        if (guidance_current(&g, i, &v)) k = (int)strlen(v.road);
        iap2_buf_free(&b);
    }
    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}
