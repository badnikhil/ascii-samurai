#include "sim_rain_call.h"

#include "fnv.h"
#include "sim.h"

/* TASTE, all of it */
#define UP_AFTER_S 0.25f /* from here on the blade points to the sky */
#define CALLED_MM_H 40.0f
#define COMES_LAG_S 1.2f /* the sky has closed after two of these */
#define STAYS_S 15.0f
#define FALLS_FROM_MM_H 1.0f
#define GUST_FROM_M 14.0f
#define THUNDERS_AT_M 450.0f

static void call(Sim *sim);
static void let_go(Atmosphere *air, const Atmosphere *before);

void sim_rain_call_step(Sim *sim) {
    RainCall *rain = &sim->rain_call;
    const HeroSword *sword = &sim->sword;
    const bool was_raised = rain->is_raised;
    rain->is_raised = sim->hero_entity != SIM_NO_HERO && sword->move == MOVE_RAISED &&
                      sword->time_s >= UP_AFTER_S;
    if (rain->is_raised) {
        if (!was_raised) {
            call(sim);
        }
        rain->stays_s = STAYS_S;
        return;
    }
    if (rain->stays_s <= 0) {
        return;
    }
    const bool came = sim->atmosphere.rain_rate_mm_h >= FALLS_FROM_MM_H;
    rain->stays_s = came ? fmaxf(rain->stays_s - SIM_DT_S, 0) : 0;
    /* else somebody has chosen other weather since */
    if (rain->stays_s == 0 && sim->atmosphere.held_rain_mm_h == CALLED_MM_H) {
        let_go(&sim->atmosphere, &rain->before);
    }
}

static void call(Sim *sim) {
    Atmosphere *air = &sim->atmosphere;
    if (sim->rain_call.stays_s <= 0) {
        sim->rain_call.before = *air;
    }
    atmosphere_hold_rain(air, CALLED_MM_H);
    atmosphere_hurry(air, COMES_LAG_S);
    wind_send_front(&sim->wind, GUST_FROM_M);
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    const Vec2 ahead = vec2_rot((Vec2){ THUNDERS_AT_M, 0 }, sim->hero.facing_rad);
    storm_glow(&sim->storm, vec2_add((Vec2){ her.x, her.y }, ahead));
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
