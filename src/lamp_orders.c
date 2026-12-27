#include "lamp_orders.h"

#include <math.h>
#include <stddef.h>

#include "fnv.h"

/* By eye, after a wick that takes: the oil on it burns up at once, then the flame settles. */
#define KINDLE_S 0.12f
#define FLARE 1.5f
#define FLARE_S 0.38f
#define WARM_GLOW 0.34f /* of a wick that is nearly lit */
/* A breath: the flame leaps, then only the wick glows on. */
#define LEAP 0.45f
#define LEAP_S 0.07f
#define DIE_S 0.10f
/* TASTE: the oil of a lantern that falls. */
#define SPILLS 2.4f
#define SPILL_RISE_S 0.04f
#define SPILL_S 0.10f
#define GUTTERS 0.45f
#define GUTTERS_HZ 7.0f
#define GUTTERS_S 0.75f

static float glow_of(float warmth);
static float knocked(float since_s);
static bool tell(LampOrders *orders, LampOrder wanted);
static int32_t find(const LampOrders *orders, Vec2 at_m);

bool lamp_orders_light(LampOrders *orders, Vec2 at_m, double now_s) {
    return tell(orders, (LampOrder){ .at_m = at_m, .since_s = now_s, .burns = true });
}

bool lamp_orders_put_out(LampOrders *orders, Vec2 at_m, double now_s) {
    return tell(orders, (LampOrder){ .at_m = at_m, .since_s = now_s, .burns = false });
}

bool lamp_orders_knock_out(LampOrders *orders, Vec2 at_m, double now_s) {
    return tell(orders, (LampOrder){ .at_m = at_m, .since_s = now_s, .is_knocked = true });
}

void lamp_orders_forget(LampOrders *orders) {
    orders->count = 0;
}

static bool tell(LampOrders *orders, LampOrder wanted) {
    const int32_t i = find(orders, wanted.at_m);
    if (i < 0) {
        if (orders->count == LAMP_ORDERS_MAX) {
            return false;
        }
        wanted.burnt_by_its_own_hour = true;
        orders->all[orders->count++] = wanted;
        return true;
    }
    LampOrder *order = &orders->all[i];
    if (order->burns != wanted.burns) {
        order->burnt = order->burns;
        order->burnt_by_its_own_hour = false;
        order->burns = wanted.burns;
        order->is_knocked = wanted.is_knocked;
        order->since_s = wanted.since_s;
    }
    return true;
}

/* the nearest within LAMP_SAME_M, or -1 */
static int32_t find(const LampOrders *orders, Vec2 at_m) {
    int32_t found = -1;
    float nearest_m = LAMP_SAME_M;
    for (int32_t i = 0; i < orders->count; i++) {
        const float far_m = vec2_len(vec2_sub(orders->all[i].at_m, at_m));
        if (far_m < nearest_m) {
            nearest_m = far_m;
            found = i;
        }
    }
    return found;
}

void lamp_orders_warm(LampOrders *orders, Vec2 at_m, float warmth) {
    const int32_t i = find(orders, at_m);
    if (i >= 0) {
        orders->all[i].warmth = clampf(warmth, 0, 1);
    }
}

/* late and then fast, as embers that are blown on */
static float glow_of(float warmth) {
    return WARM_GLOW * warmth * warmth;
}

float lamp_orders_lit(const LampOrders *orders, Vec2 at_m, double now_s, float own) {
    const int32_t i = find(orders, at_m);
    if (i < 0) {
        return own;
    }
    const LampOrder *order = &orders->all[i];
    const float was = order->burnt_by_its_own_hour ? own : (float)order->burnt;
    const float glow = glow_of(order->warmth);
    const float since_s = fmaxf((float)(now_s - order->since_s), 0);
    if (order->burns) {
        const float before = fmaxf(was, glow);
        const float taken = fminf(since_s / KINDLE_S, 1);
        return lerpf(before, 1 + (1 - before) * FLARE * expf(-since_s / FLARE_S), taken);
    }
    if (order->is_knocked) {
        return fmaxf(was * knocked(since_s), glow);
    }
    const float leap = LEAP * sinf(PI_F * fminf(since_s / LEAP_S, 1));
    return fmaxf(was * (leap + expf(-fmaxf(since_s - LEAP_S, 0) / DIE_S)), glow);
}

/* 1 at first */
static float knocked(float since_s) {
    const float past_s = fmaxf(since_s - SPILL_RISE_S, 0);
    const float flares = SPILLS * fminf(since_s / SPILL_RISE_S, 1) * expf(-past_s / SPILL_S);
    const float left = fmaxf(1 - since_s / GUTTERS_S, 0);
    const float gutters = 1 - GUTTERS * (0.5f - 0.5f * cosf(TAU_F * GUTTERS_HZ * past_s));
    return flares * left + left * left * gutters;
}

uint32_t lamp_orders_hash(uint32_t hash, const LampOrders *orders) {
    for (int32_t i = 0; i < orders->count; i++) {
        const LampOrder *order = &orders->all[i];
        const uint8_t states[] = { order->burns, order->burnt, order->burnt_by_its_own_hour,
                                   order->is_knocked };
        hash = fnv1a_bytes(hash, &order->at_m, sizeof order->at_m);
        hash = fnv1a_bytes(hash, &order->since_s, sizeof order->since_s);
        hash = fnv1a_bytes(hash, &order->warmth, sizeof order->warmth);
        hash = fnv1a_bytes(hash, states, sizeof states);
    }
    return hash;
}
