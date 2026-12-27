/* lamp_orders: lamps that somebody lights or puts out: a villager with a taper, a scripted take, a
 * gust. A lamp is named by where it stands or hangs, so the sim needs to know nothing of the sets
 * of the 3D picture. One that nobody touched keeps the hours of its house (look_lamps.h). */
#ifndef LAMP_ORDERS_H
#define LAMP_ORDERS_H
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

#define LAMP_ORDERS_MAX 96
#define LAMP_SAME_M 0.08f /* so near to its place: a lantern may hang close before a lit door */

typedef struct {
    Vec2 at_m;
    double since_s;             /* sim_time_s when it was told */
    float warmth;
    bool burns, burnt;          /* now, and before that, */
    bool burnt_by_its_own_hour; /* if nobody had told it anything before */
    bool is_knocked;            /* it went out by a fall */
} LampOrder;

typedef struct { /* zeroed: none */
    LampOrder all[LAMP_ORDERS_MAX];
    int32_t count;
} LampOrders;

/* From now on the lamp at this place burns, or does not. Told what it was told last, it stays as it
 * is and does not flare again. False: there is no room for another lamp. */
bool lamp_orders_light(LampOrders *orders, Vec2 at_m, double now_s);
bool lamp_orders_put_out(LampOrders *orders, Vec2 at_m, double now_s);
/* A lantern that falls: its oil flares up over the wick, gutters and goes out. */
bool lamp_orders_knock_out(LampOrders *orders, Vec2 at_m, double now_s);
void lamp_orders_forget(LampOrders *orders); /* all of them keep their own hours again */

/* What comes near warms a lamp that is out: 0 not at all .. 1, and its wick glows, before it is lit.
 * Only for a lamp that was told something before. */
void lamp_orders_warm(LampOrders *orders, Vec2 at_m, float warmth);

/* 0 out, 1 burning, for a moment more while it flares; `own` is what its house makes of the hour */
float lamp_orders_lit(const LampOrders *orders, Vec2 at_m, double now_s, float own);

uint32_t lamp_orders_hash(uint32_t hash, const LampOrders *orders); /* without any: `hash` itself */
#endif
