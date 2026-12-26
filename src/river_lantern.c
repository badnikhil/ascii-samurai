#include "river_lantern.h"

#include <math.h>

#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"
#include "river_flow.h"
#include "water_beds.h"

#define MASS_KG 0.25f
#define HALF_M (0.5f * LANTERN_RAFT_M)
#define TOUCHES_M 0.125f /* it counts as round where it meets things */
#define INERTIA_KGM2 (MASS_KG * LANTERN_RAFT_M * LANTERN_RAFT_M / 6)
#define WATER_KGM3 1000.0f

/* Water that goes along with a flat raft and what it rubs on: estimated from a square plate. */
#define ADDED_KG 0.10f
#define DRAG_NS_M 0.45f
#define DRAG_NS2_M2 1.1f
#define ADDED_HEAVE_KG 1.6f
#define HEAVE_DAMPING 0.12f /* of critical */
#define TURNS_WITH_WATER_S 0.9f
#define PAPER_DRAG_KG_M (0.5f * AIR_DENSITY_KGM3 * 1.1f * LANTERN_PAPER_M * LANTERN_HIGH_M)
#define WIND_AT_M 0.15f

/* The river runs slower where it is shallow (Manning: with the depth to 2/3). */
#define FULL_DEPTH_M 0.50f
#define SLOWEST_PART 0.20f
/* Along a bank the water runs beside it, not into it; and at the surface a little of it goes from
 * the bank to the middle (secondary flow; TASTE how much). */
#define BANK_DEPTH_M 0.35f
#define TO_THE_MIDDLE 0.12f
/* Behind a stone the water stands, runs back a little and swings from side to side: a number of
 * Strouhal of 0.2, as behind any post. The shape of the wake is TASTE after pictures of such. */
#define WAKE_REACH_M 2.5f
#define WAKE_STONES 4
#define RUNS_BACK 0.30f
#define SWINGS 0.55f
#define STROUHAL 0.2f

#define SPRINGS 0.25f
#define RUBS 0.25f /* friction on stones and banks */
#define AGROUND_M 0.02f

#define PUT_OUT_LEAST_MM 0.07f /* on the open top, until the flame is hit */
#define PUT_OUT_MOST_MM 0.14f
#define KINDLES_S 0.9f
#define DIES_S 0.35f
#define WAVE_REACH_M 1.5f
#define WAVE_M_PER_MPS 0.018f /* what a thrown stone lifts beside it: TASTE */
#define RIM_M 0.035f
#define FORGOTTEN_M 90.0f /* from her */

typedef struct { /* the stones near it */
    Vec2 at[WAKE_STONES];
    float radius_m[WAKE_STONES];
    int32_t count;
} Stones4;

static void know_water(LanternWater *water, const Terrain *t, Vec2 at);
static float mixed(const float at[4], Vec2 share);
static Vec2 current_at(const RiverLantern *l, const Stones4 *stones, const LanternAround *around,
                       Vec2 at);
static Stones4 stones_near(const RiverLantern *l, const LanternAround *around);
static void drift(RiverLantern *l, const LanternAround *around, float dt_s);
static void bob(RiverLantern *l, float level_m, float dt_s);
static void meet_things(RiverLantern *l, const LanternAround *around);
static void push_off(RiverLantern *l, Vec2 normal, float in_m);
static void meet_each_other(RiverLanterns *lanterns);
static void burn(RiverLantern *l, const LanternAround *around, float dt_s);

int32_t river_lantern_make(RiverLanterns *lanterns, Vec3 at, float turn_rad) {
    const uint32_t nth = lanterns->made++;
    const int32_t i = (int32_t)(nth % LANTERNS_MAX);
    const float own = hash_unit(0, 0, nth);
    lanterns->all[i] = (RiverLantern){ .state = LANTERN_IN_HAND,
                                       .at = at,
                                       .prev = at,
                                       .turn_rad = turn_rad,
                                       .prev_rad = turn_rad,
                                       .takes_mm = lerpf(PUT_OUT_LEAST_MM, PUT_OUT_MOST_MM, own),
                                       .water = { .col = -1 } };
    return i;
}

void river_lantern_kindle(RiverLantern *lantern) {
    lantern->burns = true;
    lantern->wet_mm = 0;
}

void river_lantern_let_go(RiverLantern *lantern, Vec2 mps) {
    lantern->state = LANTERN_AFLOAT;
    lantern->mps = (Vec3){ mps.x, mps.y, 0 };
}

void river_lanterns_step(RiverLanterns *lanterns, const LanternAround *around, float dt_s) {
    for (int32_t i = 0; i < LANTERNS_MAX; i++) {
        RiverLantern *l = &lanterns->all[i];
        if (l->state == LANTERN_NONE) {
            continue;
        }
        burn(l, around, dt_s);
        if (l->state != LANTERN_AFLOAT) {
            continue;
        }
        l->prev = l->at;
        l->prev_rad = l->turn_rad;
        drift(l, around, dt_s);
        meet_things(l, around);
        const Vec2 off = { l->at.x - around->her_m.x, l->at.y - around->her_m.y };
        l->state = vec2_len(off) > FORGOTTEN_M ? LANTERN_NONE : l->state;
    }
    meet_each_other(lanterns);
}

float river_depth_m(const Terrain *t, Vec2 at_m, float *out_level_m) {
    LanternWater water = { .col = -1 };
    const Vec2 post = { floorf(at_m.x), floorf(at_m.y) };
    for (int32_t i = 0; i < 4; i++) {
        water.level_m[i] =
            river_level_m(t, (Vec2){ post.x + (float)(i & 1), post.y + (float)(i >> 1) });
    }
    const float level_m = mixed(water.level_m, vec2_sub(at_m, post));
    if (out_level_m) {
        *out_level_m = level_m;
    }
    return level_m - terrain_height(t, at_m.x, at_m.y);
}

/* PERF: the current at a post is the mean of eighty round it, so it is asked once for each metre
 * that a lantern comes to, not in every step. */
static void know_water(LanternWater *water, const Terrain *t, Vec2 at) {
    const int32_t col = floor_to_i32(at.x), row = floor_to_i32(at.y);
    if (col == water->col && row == water->row) {
        return;
    }
    const LanternWater was = *water;
    water->col = col;
    water->row = row;
    for (int32_t i = 0; i < 4; i++) {
        const int32_t x = col + (i & 1), y = row + (i >> 1);
        const int32_t old = x - was.col + 2 * (y - was.row);
        const bool is_known = was.col >= 0 && x - was.col >= 0 && x - was.col < 2 &&
                              y - was.row >= 0 && y - was.row < 2;
        const Vec2 post = { (float)x, (float)y };
        water->level_m[i] = is_known ? was.level_m[old] : river_level_m(t, post);
        water->mps[i] = is_known ? was.mps[old] : river_flow_near(t, post);
    }
}

static float mixed(const float at[4], Vec2 share) {
    return lerpf(lerpf(at[0], at[1], share.x), lerpf(at[2], at[3], share.x), share.y);
}

static Stones4 stones_near(const RiverLantern *l, const LanternAround *around) {
    ColliderId near[WAKE_STONES];
    const Vec2 at = { l->at.x, l->at.y };
    const int32_t count =
        colliders_query_circle(around->colliders, at, WAKE_REACH_M, near, WAKE_STONES);
    Stones4 stones = { .count = 0 };
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(around->colliders, near[i])->shape;
        if (shape->z1 > l->at.z && shape->radius_m > 0) {
            stones.at[stones.count] = shape->at;
            stones.radius_m[stones.count++] = shape->radius_m;
        }
    }
    return stones;
}

/* Round a post in a stream: before it and beside it as an ideal fluid goes, behind it the wake. */
static Vec2 past_stone(Vec2 mps, Vec2 off, float radius_m, double time_s) {
    const float fast = vec2_len(mps);
    if (fast < 1e-3f) {
        return mps;
    }
    const Vec2 e = vec2_scale(mps, 1 / fast);
    const float x = vec2_dot(off, e) / radius_m, y = (off.y * e.x - off.x * e.y) / radius_m;
    const float r2 = fmaxf(x * x + y * y, 1), r4 = r2 * r2;
    float along = 1 - (x * x - y * y) / r4, aside = -2 * x * y / r4;
    if (x > 0) {
        const float past = (x - 1.6f) / 1.9f, wide = y / 1.1f;
        const float share = expf(-past * past - wide * wide);
        const float hz = STROUHAL * fast / (2 * radius_m);
        const float sways = sinf(TAU_F * (float)fmod((double)hz * time_s, 1));
        along = lerpf(along, -RUNS_BACK, share);
        aside = lerpf(aside, SWINGS * sways - 0.25f * y, share);
    }
    return vec2_scale((Vec2){ along * e.x - aside * e.y, along * e.y + aside * e.x }, fast);
}

static Vec2 current_at(const RiverLantern *l, const Stones4 *stones, const LanternAround *around,
                       Vec2 at) {
    const LanternWater *w = &l->water;
    const Vec2 share = { at.x - (float)w->col, at.y - (float)w->row };
    const Vec2 middle = vec2_lerp(vec2_lerp(w->mps[0], w->mps[1], share.x),
                                  vec2_lerp(w->mps[2], w->mps[3], share.x), share.y);
    const TerrainSample bed = terrain_sample(around->terrain, at.x, at.y);
    const float depth_m = mixed(w->level_m, share) - (float)bed.height_m;
    const float part = cbrtf(fmaxf(depth_m, 0) / FULL_DEPTH_M);
    Vec2 mps = vec2_scale(middle, clampf(part * part, SLOWEST_PART, 1.1f));
    const Vec2 to_bank = vec2_norm((Vec2){ bed.slope_x, bed.slope_y });
    const float near_bank = clampf(1 - depth_m / BANK_DEPTH_M, 0, 1);
    const float into = fmaxf(vec2_dot(mps, to_bank), 0) + TO_THE_MIDDLE * vec2_len(mps);
    mps = vec2_sub(mps, vec2_scale(to_bank, near_bank * into));
    for (int32_t i = 0; i < stones->count; i++) {
        mps = past_stone(mps, vec2_sub(at, stones->at[i]), stones->radius_m[i], around->time_s);
    }
    return mps;
}

static void drift(RiverLantern *l, const LanternAround *around, float dt_s) {
    const Vec2 at = { l->at.x, l->at.y };
    know_water(&l->water, around->terrain, at);
    const Stones4 stones = stones_near(l, around);
    const Vec2 here = current_at(l, &stones, around, at);
    const Vec2 east = current_at(l, &stones, around, (Vec2){ at.x + HALF_M, at.y });
    const Vec2 north = current_at(l, &stones, around, (Vec2){ at.x, at.y + HALF_M });
    /* a thing afloat turns with half the vorticity of the water */
    const float turns = 0.5f * ((east.y - here.y) - (north.x - here.x)) / HALF_M;
    l->turn_radps += (turns - l->turn_radps) * dt_s / TURNS_WITH_WATER_S;
    l->turn_rad += l->turn_radps * dt_s;

    const Vec2 past = { here.x - l->mps.x, here.y - l->mps.y };
    const Vec2 air = vec2_scale(wind_at_ref(around->wind, at.x, at.y),
                                wind_height_factor(WIND_AT_M, WIND_ROUGHNESS_SHORT_GRASS_M));
    const Vec2 push = vec2_scale(air, PAPER_DRAG_KG_M * vec2_len(air));
    const float drag = DRAG_NS_M + DRAG_NS2_M2 * vec2_len(past), heavy_kg = MASS_KG + ADDED_KG;
    l->mps.x += (drag * past.x + push.x) / heavy_kg * dt_s;
    l->mps.y += (drag * past.y + push.y) / heavy_kg * dt_s;
    l->at.x += l->mps.x * dt_s;
    l->at.y += l->mps.y * dt_s;
    const Vec2 share = { l->at.x - (float)l->water.col, l->at.y - (float)l->water.row };
    bob(l, mixed(l->water.level_m, share), dt_s);
}

/* the water it pushes away carries it, and the water that must move with it makes it slow */
static void bob(RiverLantern *l, float level_m, float dt_s) {
    const float stiff_n_m = WATER_KGM3 * GRAVITY_MPS2 * LANTERN_RAFT_M * LANTERN_RAFT_M;
    const float heavy_kg = MASS_KG + ADDED_HEAVE_KG;
    const float up_m = l->at.z - level_m, damped = 2 * HEAVE_DAMPING * sqrtf(stiff_n_m * heavy_kg);
    /* out of the water nothing but its weight pulls it down */
    const float force_n = fmaxf(-stiff_n_m * up_m, -MASS_KG * GRAVITY_MPS2) - damped * l->mps.z;
    l->mps.z += force_n / heavy_kg * dt_s;
    l->at.z += l->mps.z * dt_s;
}

static void meet_things(RiverLantern *l, const LanternAround *around) {
    ColliderId near[WAKE_STONES];
    const int32_t count = colliders_query_circle(around->colliders, (Vec2){ l->at.x, l->at.y },
                                                 TOUCHES_M, near, WAKE_STONES);
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(around->colliders, near[i])->shape;
        const ShapeGap gap = shape_footprint_gap(shape, (Vec2){ l->at.x, l->at.y });
        if (shape->z1 > l->at.z && gap.gap_m < TOUCHES_M) {
            push_off(l, (Vec2){ gap.normal.x, gap.normal.y }, TOUCHES_M - gap.gap_m);
        }
    }
    const TerrainSample ground = terrain_sample(around->terrain, l->at.x, l->at.y);
    const float under_m = l->at.z - (float)ground.height_m;
    const float steep = hypotf(ground.slope_x, ground.slope_y);
    if (under_m < AGROUND_M && steep > 1e-3f) { /* the bank lets it no farther up */
        const Vec2 down = { -ground.slope_x / steep, -ground.slope_y / steep };
        push_off(l, down, fminf((AGROUND_M - under_m) / steep, 0.01f));
    }
}

static void push_off(RiverLantern *l, Vec2 normal, float in_m) {
    l->at.x += normal.x * in_m;
    l->at.y += normal.y * in_m;
    const Vec2 along = { -normal.y, normal.x };
    const float into = -(l->mps.x * normal.x + l->mps.y * normal.y);
    if (into <= 0) {
        return;
    }
    const float slides = l->mps.x * along.x + l->mps.y * along.y - TOUCHES_M * l->turn_radps;
    const float gives = (1 + SPRINGS) * into;
    const float rubs = clampf(-slides / 3, -RUBS * gives, RUBS * gives);
    l->mps.x += normal.x * gives + along.x * rubs;
    l->mps.y += normal.y * gives + along.y * rubs;
    l->turn_radps -= TOUCHES_M * MASS_KG / INERTIA_KGM2 * rubs;
}

static void meet_each_other(RiverLanterns *lanterns) {
    for (int32_t i = 0; i < LANTERNS_MAX; i++) {
        for (int32_t j = i + 1; j < LANTERNS_MAX; j++) {
            RiverLantern *a = &lanterns->all[i], *b = &lanterns->all[j];
            const Vec2 way = { a->at.x - b->at.x, a->at.y - b->at.y };
            const float far_m = vec2_len(way), in_m = 2 * TOUCHES_M - far_m;
            if (a->state != LANTERN_AFLOAT || b->state != LANTERN_AFLOAT || in_m <= 0 ||
                far_m <= 0) {
                continue;
            }
            const Vec2 out = vec2_scale(way, 1 / far_m);
            const float meet = (b->mps.x - a->mps.x) * out.x + (b->mps.y - a->mps.y) * out.y;
            const float half = 0.5f * (1 + SPRINGS) * fmaxf(meet, 0);
            a->mps.x += half * out.x;
            a->mps.y += half * out.y;
            b->mps.x -= half * out.x;
            b->mps.y -= half * out.y;
            a->at = vec3_add(a->at, (Vec3){ 0.5f * in_m * out.x, 0.5f * in_m * out.y, 0 });
            b->at = vec3_sub(b->at, (Vec3){ 0.5f * in_m * out.x, 0.5f * in_m * out.y, 0 });
        }
    }
}

/* what fell into the water beside it lifts it; over the rim it comes in */
static void feel_waves(RiverLantern *l, const Bodies *bodies) {
    for (int32_t i = 0; i < bodies->impact_count; i++) {
        const GroundImpact *hit = &bodies->impacts[i];
        const Vec2 off = { hit->pos.x - l->at.x, hit->pos.y - l->at.y };
        const float far_m = vec2_len(off);
        if (far_m > WAVE_REACH_M || hit->pos.z > l->at.z) {
            continue;
        }
        const float wave_m = WAVE_M_PER_MPS * hit->normal_speed_mps / sqrtf(fmaxf(far_m / 0.1f, 1));
        const float away = far_m > 1e-3f ? -5 * wave_m / far_m : 0;
        l->mps = vec3_add(l->mps, (Vec3){ off.x * away, off.y * away, 10 * wave_m });
        l->burns = l->burns && wave_m < RIM_M;
    }
}

/* the rain knows its curtains and what keeps it off only round her; farther away it is the mean */
static float rain_on_it_mm_h(const RiverLantern *l, const LanternAround *around) {
    const Vec2 at = { l->at.x, l->at.y }, off = vec2_sub(at, around->her_m);
    const float known_m = 0.5f * RAIN_BOX_M - 1;
    return fmaxf(fabsf(off.x), fabsf(off.y)) < known_m ? rain_rate_at(around->rain, at)
                                                       : around->rain->rate_mm_h;
}

static void burn(RiverLantern *l, const LanternAround *around, float dt_s) {
    l->prev_glow = l->glow;
    l->wet_mm += rain_on_it_mm_h(l, around) / 3600 * dt_s;
    l->burns = l->burns && l->wet_mm < l->takes_mm;
    if (l->state == LANTERN_AFLOAT) {
        feel_waves(l, around->bodies);
    }
    l->glow = clampf(l->glow + (l->burns ? dt_s / KINDLES_S : -dt_s / DIES_S), 0, 1);
}

uint32_t river_lanterns_hash(const RiverLanterns *lanterns) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &lanterns->made, sizeof lanterns->made);
    for (int32_t i = 0; i < LANTERNS_MAX; i++) {
        const RiverLantern *l = &lanterns->all[i];
        const uint32_t is[] = { (uint32_t)l->state, l->burns };
        const float state[] = { l->at.x,  l->at.y,   l->at.z,     l->mps.x,
                                l->mps.y, l->mps.z,  l->turn_rad, l->turn_radps,
                                l->glow,  l->wet_mm, l->takes_mm };
        hash = fnv1a_bytes(fnv1a_bytes(hash, is, sizeof is), state, sizeof state);
    }
    return hash;
}
