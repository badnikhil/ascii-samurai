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
#define ENDS_LAG_S 0.75f /* a downpour is a drizzle after a second and a half */
#define CLEAR_AFTER_HERS_S 8.0f
#define CLEAR_AFTER_RAIN_S 120.0f /* when it rained before she called any */
/* halfway down to the horizon in a second, all the way in two and a half */
#define PARTS_MPS 120.0f
#define PARTS_MPS2 160.0f
#define LIGHT_FROM_M 80.0f /* the light comes back while they part from here to there */
#define LIGHT_WHOLE_M 500.0f
#define THUNDER_FAR_M 1000.0f

static void gather_clouds(Sim *sim);
static void strike_blade(Sim *sim);
static void end_rain(Sim *sim);
static void let_go(Atmosphere *air, const Atmosphere *before);

void sim_rain_call_step(Sim *sim) {
    RainCall *rain = &sim->rain_call;
    const HeroSword *sword = &sim->sword;
    const bool was_raised = rain->is_raised, was_swept = rain->is_swept;
    const SwordMoveId move = sim->hero_entity != SIM_NO_HERO ? sword->move : MOVE_SHEATHED;
    rain->is_raised = move == MOVE_RAISED;
    rain->is_swept = move == MOVE_SWEEPS_RAIN &&
                     sword->time_s >= hero_sword_move(sword, MOVE_SWEEPS_RAIN)->over_s;
    if (sim->atmosphere.held_lag_s <= 0) { /* somebody has chosen other weather since */
        rain->has_ended = false;
    }
    sim->sword.rain_falls = sim->atmosphere.rain_rate_mm_h > 0 && !rain->has_ended;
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
    if (rain->is_swept && !was_swept) {
        end_rain(sim);
    }
    if (rain->stays_s <= 0) {
        return;
    }
    rain->ended_s += SIM_DT_S;
    rain->stays_s = rain->has_struck || rain->has_ended ? fmaxf(rain->stays_s - SIM_DT_S, 0) : 0;
    /* only what she called is in such a hurry: else somebody has chosen other weather since */
    if (rain->stays_s == 0 && sim->atmosphere.held_lag_s > 0) {
        let_go(&sim->atmosphere, &rain->before);
        rain->has_ended = false;
    }
}

static void gather_clouds(Sim *sim) {
    RainCall *rain = &sim->rain_call;
    Atmosphere *air = &sim->atmosphere;
    const bool are_there = air->rain_rate_mm_h > 0 && !rain->has_ended;
    rain->has_struck = rain->has_ended = false;
    if (rain->stays_s <= 0) {
        rain->before = *air;
    }
    if (!are_there) {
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

/* The last of the storm goes where the wind blows. */
static void end_rain(Sim *sim) {
    RainCall *rain = &sim->rain_call;
    Atmosphere *air = &sim->atmosphere;
    if (rain->stays_s <= 0) {
        rain->before = *air;
    }
    rain->has_ended = true;
    rain->ended_s = 0;
    rain->stays_s = rain->before.rain_rate_mm_h > 0 ? CLEAR_AFTER_RAIN_S : CLEAR_AFTER_HERS_S;
    if (air->holds_cold) {
        atmosphere_hold_snow(air, 0, air->held_c);
    } else {
        atmosphere_hold_rain(air, 0);
    }
    atmosphere_hurry(air, ENDS_LAG_S);
    hero_shy_look_up(&sim->shy);
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Vec2 way = vec2_norm(air->wind_mean_mps);
    const Vec2 there = vec2_add((Vec2){ her.x, her.y }, vec2_scale(way, THUNDER_FAR_M));
    storm_glow_away(&sim->storm, there, way);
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

float rain_call_parted_m(const RainCall *call) {
    return call->has_ended ? (PARTS_MPS + PARTS_MPS2 * call->ended_s) * call->ended_s : 0;
}

float rain_call_cover_over_her(const RainCall *call, float cover) {
    return cover * (1 - smoothf(LIGHT_FROM_M, LIGHT_WHOLE_M, rain_call_parted_m(call)));
}

uint32_t rain_call_hash(uint32_t hash, const RainCall *call) {
    return call->stays_s > 0 ? fnv1a_bytes(hash, &call->stays_s, sizeof call->stays_s) : hash;
}
