/*
 * CarPlay turn-by-turn state, from the iAP2 messages 0x5201 RouteGuidanceUpdate,
 * 0x5202 RouteGuidanceManeuverUpdate and 0x5204 LaneGuidanceInfoUpdate. The parameter numbers, the timeouts
 * and the maneuver types follow DiPlay (hud/BydHudRouteState.kt,
 * hud/BydManeuverCodes.kt, iap2/message/Iap2LaneGuidance.kt).
 *
 * No locking and no I/O: the caller serialises the calls and passes the time.
 */
#ifndef IAP2_GUIDANCE_H
#define IAP2_GUIDANCE_H

#include <stddef.h>
#include <stdint.h>

#define GUIDANCE_ROAD_BYTES 65   /* 64 is what put_components (iap2_messages.c) asks for, plus the NUL */
#define GUIDANCE_STORED 16       /* maneuver details kept; the phone is told 8 */
#define GUIDANCE_STALE_MS 30000  /* nothing from the phone for this long: no guidance */
#define GUIDANCE_EMPTY_MS 3000   /* the phone sends short empty maneuver lists, e.g. while rerouting */
#define GUIDANCE_GUESS_MS 1000   /* a maneuver whose number no list gives this long after it came: see last */

#define GUIDANCE_LANES 16        /* lanes kept, left to right */
#define GUIDANCE_DIST_TEXT 12    /* the phone's own distance text, e.g. "0.3" */

enum guidance_turn {
    GUIDANCE_TURN_NONE = 0, /* a type we do not know: show no arrow rather than a wrong one */
    GUIDANCE_TURN_STRAIGHT,
    GUIDANCE_TURN_SLIGHT_LEFT,
    GUIDANCE_TURN_SLIGHT_RIGHT,
    GUIDANCE_TURN_LEFT,
    GUIDANCE_TURN_RIGHT,
    GUIDANCE_TURN_SHARP_LEFT,
    GUIDANCE_TURN_SHARP_RIGHT,
    GUIDANCE_TURN_U_LEFT,
    GUIDANCE_TURN_U_RIGHT,
    GUIDANCE_TURN_ROUNDABOUT,      /* roundabout_exit: 1..19, 0 = not given */
    GUIDANCE_TURN_ROUNDABOUT_EXIT, /* leave it now */
    GUIDANCE_TURN_DESTINATION
};

/* The next maneuver, ready to be shown. */
struct guidance_view {
    int index;               /* the phone's number for this maneuver */
    int apple_type;          /* as received */
    enum guidance_turn turn;
    int roundabout_exit;
    int left_hand;           /* left-hand traffic */
    int has_angle, angle;    /* the way out, clockwise from straight on; only where the phone sends it */
    uint32_t distance_m;     /* to the maneuver */
    int distance_fresh;      /* 0: this maneuver came without its own distance yet (distance_m is the last one's) */
    char distance_text[GUIDANCE_DIST_TEXT]; /* as the phone shows it, "" if not sent */
    int distance_units;      /* with distance_text: 0 km, 1 mi, 2 m, 3 yd, 4 ft; -1 not sent */
    int has_remaining;
    uint32_t remaining_m;    /* to the destination */
    char road[GUIDANCE_ROAD_BYTES]; /* UTF-8: the road turned onto, else the current one */
    int road_is_next;               /* 1: it is the road turned onto */
};

/* One lane of the road ahead. Angles in degrees: 0 straight on, negative left, positive right. */
struct guidance_lane {
    int index;
    int recommended;
    int angle;
    int has_highlight; /* the direction to take in this lane, when the phone names it */
    int highlight;
};

struct guidance_maneuver {
    int used;
    unsigned age;
    uint16_t index;
    uint8_t type;
    uint8_t left_hand;
    uint8_t has_angle;
    int16_t angle;
    char road[GUIDANCE_ROAD_BYTES];
};

struct guidance {
    struct guidance_maneuver stored[GUIDANCE_STORED];
    unsigned stamp;
    int active;       /* a route is set */
    int index;        /* current maneuver, -1 = none yet */
    uint32_t distance_m;
    int distance_fresh;
    char distance_text[GUIDANCE_DIST_TEXT];
    int distance_units;
    int has_remaining;
    uint32_t remaining_m;
    char road[GUIDANCE_ROAD_BYTES];
    long long updated_ms;
    int empty;        /* the last maneuver list was empty, since empty_ms */
    long long empty_ms;
    /* An iPhone may set a route, take it back and set it again within a few ms. It then sends the maneuver (0x5202) again
     * and the distance to it 20 times a second, but not its number (0x5201 parameter 13) until the next maneuver is due:
     * a whole route of 377 s without a turn shown (car, 25 Dec 2026). So a distance without a number is taken to be to the
     * maneuver that came last: in 205 of 205 changes with a number the maneuver shown was of the last one's type. */
    int last;         /* number of the last 0x5202 since the route or its list was cleared, -1 = none */
    long long last_ms;
    int list_empty;   /* the last list the phone sent was empty */
    int guessed;      /* index is last, not from a list */
    struct guidance_lane lanes[GUIDANCE_LANES]; /* the last 0x5204; an empty one clears them */
    int lane_count;
};

void guidance_init(struct guidance *g);
/* Takes any message; others than 0x5201, 0x5202, 0x5204 and malformed ones change
 * nothing. Returns 1 if the state was updated, else 0. */
int guidance_message(struct guidance *g, uint16_t id, const uint8_t *body, size_t len,
                     long long now_ms);
/* Fills `out` and returns 1 if there is a maneuver to show now, else 0. Ask
 * again at least once a second: guidance also ends by timeout. */
int guidance_current(const struct guidance *g, long long now_ms, struct guidance_view *out);

/* The lanes to show now, by index; returns how many, 0 without current guidance. */
int guidance_lanes(const struct guidance *g, long long now_ms, struct guidance_lane out[GUIDANCE_LANES]);

const char *guidance_turn_name(enum guidance_turn turn);

/* When to ask the phone for its guidance again (0x5203, then 0x5200 as after the connection). An app that ends its route
 * has the phone say so twice: first "no route" with the app's name and whether it shows the route (parameters 15, 18 to 20),
 * then "no route" alone. Three times in 17 routes (Yandex Navigator, car, 25 to 28 Dec 2026; 0.07, 0.14 and 5 s after the
 * start) "no route" came alone, in the middle of the guidance, and then nothing for the rest of the drive, though CarPlay's
 * screen went on. It also comes alone when the app itself is gone (twice, the app's language changed). So: asked again
 * after such an end, and when nothing comes for GUIDANCE_SILENT_MS on a route (8.8 s was the longest pause in 12 drives).
 * Whether the phone then goes on is not known yet; the log tells (cicplay.c). */
#define GUIDANCE_LOST_MS 2000    /* after the end: the app may set its route again by itself */
#define GUIDANCE_SILENT_MS 12000
#define GUIDANCE_LIVES_MS 3000   /* guidance that goes on this long after an ask is back */
#define GUIDANCE_STOP_MS 500     /* from the 0x5203 to the 0x5200 */
#define GUIDANCE_ANSWER_MS 5000  /* a start this long after an ask is not its answer */
#define GUIDANCE_ASKS 8          /* for one route */
#define GUIDANCE_ASKS_ALL 60     /* for one connection */

enum guidance_ask { GUIDANCE_ASK_NOTHING, GUIDANCE_ASK_STOP, GUIDANCE_ASK_START };

struct guidance_watch {
    int seen;            /* a 0x5201 with a state came */
    int route;           /* the last one's state is that of a route */
    int cut;             /* the route ended without a word from the app */
    long long begin_ms;  /* the first message with this route */
    long long last_ms;
    int lost;            /* 1 cut, 2 silence */
    int stopped;         /* 0x5203 is out, its 0x5200 is not */
    int asks, asks_all;
    long long asked_ms;  /* the last 0x5203 or 0x5200 */
    long long next_ms;   /* not before */
};

void guidance_watch_init(struct guidance_watch *w);
/* Every message from the phone; others than 0x5201 change nothing. */
void guidance_watch_message(struct guidance_watch *w, uint16_t id, const uint8_t *body, size_t len, long long now_ms);
/* What to send now; call it a few times a second, and guidance_watch_sent() with what became of it. */
enum guidance_ask guidance_watch_due(struct guidance_watch *w, long long now_ms);
void guidance_watch_sent(struct guidance_watch *w, enum guidance_ask ask, int ok, long long now_ms);

/* For the log: which parameters a message has and how long each is ("0:2 1:1 3:23 ..."), never what is in them
 * (streets, destinations: cp_log.h). Returns the set of their numbers below 32, 0 for a malformed message. */
uint32_t guidance_fields(const uint8_t *body, size_t len, char *out, size_t cap);
/* The shape of a text parameter, for the log: every letter is 'a' (ASCII) or 'z' (any other), every digit '9', blanks and
 * punctuation stay; at most cap - 1 characters. "" without the parameter. */
void guidance_shape(const uint8_t *body, size_t len, uint16_t id, char *out, size_t cap);
/* The app that guides (0x5201 parameter 19), by a list of known names; "other", or "" without the parameter. */
const char *guidance_source(const uint8_t *body, size_t len, unsigned *name_len);

#endif
