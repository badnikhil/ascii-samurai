#include "sim_rain_call.h"

#include "fnv.h"
#include "sim.h"

/* TASTE, all of it */
#define CLOUDS_LAG_S 0.45f /* closed over her as the blade is up */
#define RAIN_LAG_S 0.9f    /* first drops with the bolt, a downpour a second after it */
#define CALLED_MM_H 40.0f
#define STAYS_S 15.0f
#define GUST_FROM_M 14.0f
#define GUST_SPEED_UP 0.5f

static void gather_clouds(Sim *sim);
static void strike_blade(Sim *sim);
static void let_go(Atmosphere *air, const Atmosphere *before);

void sim_rain_call_step(Sim *sim) {
    RainCall *rain = &sim->rain_call;
    const HeroSword *sword = &sim->sword;
    const bool was_raised = rain->is_raised;
    rain->is_raised = sim->hero_entity != SIM_NO_HERO && sword->move == MOVE_RAISED;
    if (rain->is_raised) {
        if (!was_raised) {
            gather_clouds(sim);
        }
        if (!rain->has_struck && sword->time_s >= hero_sword_move(sword, MOVE_RAISED)->over_s) {
            strike_blade(sim);
        }
        rain->stays_s = STAYS_S;
        return;
    }
    if (rain->stays_s <= 0) {
        return;
    }
    rain->stays_s = rain->has_struck ? fmaxf(rain->stays_s - SIM_DT_S, 0) : 0;
    /* only what she called is in such a hurry: else somebody has chosen other weather since */
    if (rain->stays_s == 0 && sim->atmosphere.held_lag_s > 0) {
        let_go(&sim->atmosphere, &rain->before);
    }
}

static void gather_clouds(Sim *sim) {
    RainCall *rain = &sim->rain_call;
    Atmosphere *air = &sim->atmosphere;
    rain->has_struck = false;
    if (rain->stays_s <= 0) {
        rain->before = *air;
    }
    if (air->rain_rate_mm_h <= 0) { /* else they are there already */
        atmosphere_hold(air, REGIME_OVERCAST);
        atmosphere_hurry(air, CLOUDS_LAG_S);
    }
    wind_send_front(&sim->wind, GUST_FROM_M, GUST_SPEED_UP);
}

/* The bolt comes down to the point of her blade, and with it the first drops. */
static void strike_blade(Sim *sim) {
    sim->rain_call.has_struck = true;
    storm_strike_at(&sim->storm, sim->sword.sweep.tip);
    atmosphere_hold_rain(&sim->atmosphere, CALLED_MM_H);
    atmosphere_hurry(&sim->atmosphere, RAIN_LAG_S);
}

static void let_go(Atmosphere *air, const Atmosphere *before) {
    if (!before->is_held) {
        atmosphere_release(air);
    } else if (before->holds_cold) {
        atmosphere_hold_snow(air, before->held_rain_mm_h, before->held_c);
    } else if (before->held_rain_mm_h > 0) {
        atmosphere_hold_rain(air, before->held_rain_mm_h);
    } else {
        atmosphere_hold(air, before->regime);
    }
}

uint32_t rain_call_hash(uint32_t hash, const RainCall *call) {
    return call->stays_s > 0 ? fnv1a_bytes(hash, &call->stays_s, sizeof call->stays_s) : hash;
}
