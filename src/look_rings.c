#include "look_rings.h"

#include <math.h>

#include "leaves.h"
#include "look_bell.h"
#include "look_boat.h"
#include "look_swim.h"
#include "sim.h"

#define LEG_M 0.13f
#define LEG_PUSH 0.30f  /* in one step, for each m/s it goes through the water */
#define STEP_PUSH 5.0f    /* as she sets it down: a ring that is seen across the canal */
#define RAIN_LEAST_MM_SEEN 1.5f /* a smaller drop leaves no ring that is seen */
#define RAIN_PUSH 0.20f /* for the square of its mm */
#define KOI_PUSH 1.0f
#define FIN_UNDER_M 0.30f /* a fish that swims less deep than this lifts the water */
#define FIN_PUSH 0.18f
#define LEAF_PUSH 0.05f
#define TIP_OVER_M 0.30f /* so close over the water her blade draws it along */
#define TIP_PUSH 0.035f
#define BLOW_PUSH 5.0f
#define STONE_PUSH 0.35f /* for each m/s it falls in with */
#define GAP_S 0.5 /* a longer one is another scene, or a clock that was set */

static float water_level_m(const Sim *sim, Vec2 at);
static void drop_her_legs(LookRings *rings, const Sim *sim);
static void drop_her_blade(LookRings *rings, const Sim *sim);
static void drop_what_falls(LookRings *rings, const Sim *sim);
static void drop_leaves(LookRings *rings, const Leaves *leaves);
static void drop_rain(LookRings *rings, const Rain *rain);
static void drop_koi(LookRings *rings, const Koi *koi);

void look_rings_drop(LookRings *rings, Vec2 at, float broad_m, float push) {
    if (rings->count < RINGS_MAX) {
        rings->drops[rings->count++] =
            (Vec4){ at.x - rings->origin.x, at.y - rings->origin.y, broad_m, push };
    }
}

void look_rings_wake(LookRings *rings, Vec2 at, Vec2 ahead, float half_m, float push) {
    look_rings_drop(rings, vec2_add(at, vec2_scale(ahead, half_m)), half_m, -push);
    look_rings_drop(rings, vec2_sub(at, vec2_scale(ahead, half_m)), half_m, push);
}

void look_rings_collect(LookRings *rings, const RingsFrom *from) {
    const Sim *sim = from->sim;
    const double since_s = from->time_s - rings->at_s;
    rings->is_new = since_s < 0 || since_s > GAP_S;
    rings->since_s = rings->is_new ? 0 : (float)since_s;
    rings->at_s = from->time_s;
    rings->origin = from->origin;
    const Vec3 her = sim_hero_motion(sim).pos;
    rings->centre = (Vec2){ her.x, her.y };
    rings->rocks = sim->koi.pond.rocks;
    rings->count = 0;
    if (rings->is_new) {
        rings->landed = sim->rain.landed;
        rings->rung = sim->koi.rung;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            rings->stood[side] = sim->gait.foot[side].planted;
        }
    }
    const uint32_t step = (uint32_t)(from->time_s * SIM_HZ);
    if (step != rings->step) { /* there are more pictures than steps */
        rings->step = step;
        if (sim->swim.floats) {
            look_swim_rings(rings, sim);
        } else {
            drop_her_legs(rings, sim);
        }
        look_swim_rings_of_things(rings, sim);
        look_boat_rings(rings, sim);
        look_bell_rings(rings, sim);
        drop_her_blade(rings, sim);
        drop_what_falls(rings, sim);
        drop_leaves(rings, from->leaves);
        drop_koi(rings, &sim->koi);
        drop_rain(rings, &sim->rain); /* last: it may fill the list */
    }
}

/* -INFINITY on dry land */
static float water_level_m(const Sim *sim, Vec2 at) {
    if (sim->koi.count > 0 && koi_shore(&sim->koi.pond, at) < 1) {
        return sim->koi.pond.surface_m;
    }
    const float level_m = sim->biomes.biome ? biomes_water_level_m(&sim->biomes, &sim->terrain, at)
                                            : sim->terrain.sea_level_m;
    return level_m > terrain_height(&sim->terrain, at.x, at.y) ? level_m : -INFINITY;
}

/* the field leaves out what is not on water */
static void drop_her_legs(LookRings *rings, const Sim *sim) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &sim->gait.foot[side];
        const Vec2 goes = { foot->path_vel.x, foot->path_vel.y };
        const float mps = vec2_len(goes);
        if (!foot->planted && mps > 0.1f) {
            look_rings_wake(rings, (Vec2){ foot->ankle.x, foot->ankle.y },
                            vec2_scale(goes, 1 / mps), LEG_M, LEG_PUSH * fminf(mps, 4));
        }
        if (foot->planted && !rings->stood[side]) {
            look_rings_drop(rings, (Vec2){ foot->sole.x, foot->sole.y }, 0.16f, STEP_PUSH);
        }
        rings->stood[side] = foot->planted;
    }
}

static void drop_her_blade(LookRings *rings, const Sim *sim) {
    const SwordSweep *sweep = &sim->sword.sweep;
    if (!sweep->cutting) {
        return;
    }
    const Vec2 tip = { sweep->tip.x, sweep->tip.y };
    const float over_m = fmaxf(sweep->tip.z - water_level_m(sim, tip), 0);
    if (over_m < TIP_OVER_M) {
        look_rings_drop(rings, tip, 0.08f, TIP_PUSH * sweep->tip_mps * (1 - over_m / TIP_OVER_M));
    }
}

/* what was thrown, and the blow she stops dead over the water */
static void drop_what_falls(LookRings *rings, const Sim *sim) {
    for (int32_t i = 0; i < sim->bodies.impact_count; i++) {
        const GroundImpact *hit = &sim->bodies.impacts[i];
        const Vec2 at = { hit->pos.x, hit->pos.y };
        if (hit->pos.z < water_level_m(sim, at)) {
            look_rings_drop(rings, at, 0.12f, STONE_PUSH * fminf(hit->normal_speed_mps, 8));
        }
    }
    if (sim->shock.is_on && sim->shock.age_s <= 1.5f * SIM_DT_S) {
        look_rings_drop(rings, (Vec2){ sim->shock.at.x, sim->shock.at.y }, 0.35f,
                        BLOW_PUSH * sim->shock.hard);
    }
}

static void drop_leaves(LookRings *rings, const Leaves *leaves) {
    for (int32_t i = 0; leaves && i < leaves->flying_count; i++) {
        const Leaf *leaf = &leaves->flying[i];
        if (leaf->state == LEAF_FLOATS && leaf->age_s <= 0) { /* it has just come down */
            look_rings_drop(rings, (Vec2){ leaf->at.x, leaf->at.y }, 0.06f, LEAF_PUSH);
        }
    }
}

static void drop_rain(LookRings *rings, const Rain *rain) {
    if (rain->landed - rings->landed > RAIN_LANDINGS) {
        rings->landed = rain->landed - RAIN_LANDINGS;
    }
    for (; rings->landed != rain->landed; rings->landed++) {
        const RainLanding *one = &rain->landings[rings->landed % RAIN_LANDINGS];
        /* the rain takes the pond of a garden for ground */
        if (one->diameter_mm > RAIN_LEAST_MM_SEEN &&
            (one->surface == RAIN_ON_WATER || one->surface == RAIN_BY_FOOT ||
             one->surface == RAIN_ON_GROUND)) {
            look_rings_drop(rings, (Vec2){ one->at.x, one->at.y }, 0.07f,
                            RAIN_PUSH * fminf(one->diameter_mm * one->diameter_mm, 5));
        }
    }
}

static void drop_koi(LookRings *rings, const Koi *koi) {
    for (; koi->count > 0 && rings->rung != koi->rung; rings->rung++) {
        const KoiRing *ring = &koi->rings[rings->rung % KOI_RINGS];
        look_rings_drop(rings, ring->at_m, 0.08f, KOI_PUSH * ring->strength);
    }
    for (int32_t i = 0; i < koi->count; i++) {
        const KoiFish *fish = &koi->fish[i];
        const float near = 1 - fish->now.under_m / FIN_UNDER_M;
        if (near > 0 && !(koi->held >> i & 1u)) {
            const Vec2 ahead = { cosf(fish->now.heading_rad), sinf(fish->now.heading_rad) };
            look_rings_wake(rings, fish->now.at_m, ahead, 0.07f,
                            FIN_PUSH * near * fish->speed_mps);
        }
    }
}
