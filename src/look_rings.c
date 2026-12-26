#include "look_rings.h"

#include <math.h>

#include "look_swim.h"
#include "sim.h"

#define LEG_M 0.10f
#define LEG_PUSH 0.09f /* in one step, for each m/s it goes through the water */
#define RAIN_PUSH 0.05f /* for each mm of a drop */
#define KOI_PUSH 0.35f
#define GAP_S 0.5 /* a longer one is another scene, or a clock that was set */

static void drop_her_legs(LookRings *rings, const Sim *sim);
static void drop_rain(LookRings *rings, const Rain *rain);
static void drop_koi(LookRings *rings, const Koi *koi);

void look_rings_drop(LookRings *rings, Vec2 at, float broad_m, float push) {
    if (rings->count < RINGS_MAX) {
        rings->drops[rings->count++] =
            (Vec4){ at.x - rings->origin.x, at.y - rings->origin.y, broad_m, push };
    }
}

void look_rings_collect(LookRings *rings, const Sim *sim, Vec3 origin, double time_s) {
    const double since_s = time_s - rings->at_s;
    rings->is_new = since_s < 0 || since_s > GAP_S;
    rings->since_s = rings->is_new ? 0 : (float)since_s;
    rings->at_s = time_s;
    rings->origin = origin;
    const Vec3 her = sim_hero_motion(sim).pos;
    rings->centre = (Vec2){ her.x, her.y };
    rings->count = 0;
    if (rings->is_new) {
        rings->landed = sim->rain.landed;
        rings->rung = sim->koi.rung;
    }
    const uint32_t step = (uint32_t)(time_s * SIM_HZ);
    if (step != rings->step) { /* there are more pictures than steps */
        rings->step = step;
        if (sim->swim.floats) {
            look_swim_rings(rings, sim);
        } else {
            drop_her_legs(rings, sim);
        }
        drop_koi(rings, &sim->koi);
        drop_rain(rings, &sim->rain); /* last: it may fill the list */
    }
}

/* the field leaves out what is not on water */
static void drop_her_legs(LookRings *rings, const Sim *sim) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &sim->gait.foot[side];
        const Vec3 vel = foot->planted ? (Vec3){ 0, 0, 0 } : foot->path_vel;
        const float mps = sqrtf(vec3_dot(vel, vel));
        if (mps > 0.1f) {
            look_rings_drop(rings, (Vec2){ foot->ankle.x, foot->ankle.y }, LEG_M,
                            LEG_PUSH * fminf(mps, 3));
        }
    }
}

static void drop_rain(LookRings *rings, const Rain *rain) {
    if (rain->landed - rings->landed > RAIN_LANDINGS) {
        rings->landed = rain->landed - RAIN_LANDINGS;
    }
    for (; rings->landed != rain->landed; rings->landed++) {
        const RainLanding *one = &rain->landings[rings->landed % RAIN_LANDINGS];
        if (one->surface == RAIN_ON_WATER || one->surface == RAIN_BY_FOOT) {
            look_rings_drop(rings, (Vec2){ one->at.x, one->at.y }, 0.07f,
                            RAIN_PUSH * one->diameter_mm);
        }
    }
}

static void drop_koi(LookRings *rings, const Koi *koi) {
    for (; koi->count > 0 && rings->rung != koi->rung; rings->rung++) {
        const KoiRing *ring = &koi->rings[rings->rung % KOI_RINGS];
        look_rings_drop(rings, ring->at_m, 0.08f, KOI_PUSH * ring->strength);
    }
}
