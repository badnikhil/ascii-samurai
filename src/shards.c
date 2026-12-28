#include "shards.h"

#include <math.h>

#include "bodies.h"
#include "fnv.h"
#include "hash.h"
#include "physics_constants.h"
#include "rotation.h"
#include "village_jars.h"

#define WALL_M 0.011f
#define CRACKS_SHARE 0.25f /* of the energy of a blow goes into new surface; estimated */
#define RINGS_MAX 6
#define SPOKES_MAX 14
#define LEAST_SHARDS 7
#define MOST_SHARDS 60
#define CORNER_MOVES 0.28f /* of the way to the next crack: they do not run straight */
#define FLIES_SHARE 0.25f  /* of the energy of a blow becomes the flight of the shards; estimated */
#define DRIVEN_M 0.16f     /* so far from the blow the wall is driven along with it */
#define WATER_THROWS 0.45f /* of the speed at which water would leave there (Torricelli) */
#define DRY_FALLS_OUT_MPS 0.35f
#define FASTEST_MPS 6.0f

#define SHORT_STEPS 4
#define ROUNDS 4
#define TOUCHES_MAX 24
#define SHAPES_MAX 6
#define LETS_M 0.001f
#define MENDS_SHARE 0.15f
#define MENDS_MPS 0.5f
#define DENT_M 0.002f /* what it lies on gives way so much: that ends its rocking */
#define STILL_MPS 0.045f
#define STILL_RADPS 0.5f
#define SLEEPS_STEPS 24
#define WAKES_M 0.16f     /* a foot so near, */
#define WAKES_MPS 0.5f    /* and so fast */

typedef struct { /* cracks round the blow */
    const ShardsBlow *blow;
    Vec3 pole, across, up; /* from the middle of the jar: to the blow, and square to that */
    int32_t rings, spokes;
    uint32_t seed;
} Web;

typedef struct {
    Vec3 arm, normal, moves_mps; /* the last: of what it touches */
    float friction, per_ns, leaves_mps, pushed_ns;
    Vec3 held_ns, stilled;
} Touch;

typedef struct {
    Touch all[TOUCHES_MAX];
    int32_t count;
} Touches;

/* so many shards that the edges between them cost their share of the energy: n shards of a wall of
 * area A have cracks 2 sqrt(n A) long */
static int32_t shards_for(const VillageProp *what, float energy_j) {
    const float area_m2 = TAU_F * what->half_m.x * what->tall_m;
    const float crack_m = CRACKS_SHARE * energy_j / (SHARDS_CRACK_J_PER_M2 * WALL_M);
    return (int32_t)clampf(crack_m * crack_m / (4 * area_m2), LEAST_SHARDS, MOST_SHARDS);
}

static Web web_of(const ShardsBlow *blow, uint32_t seed) {
    Web web = { .blow = blow, .seed = seed };
    web.pole = vec3_norm(vec3_sub(blow->at, blow->middle));
    const Vec3 hint = fabsf(web.pole.z) > 0.9f ? (Vec3){ 1, 0, 0 } : (Vec3){ 0, 0, 1 };
    web.across = vec3_norm(vec3_cross(hint, web.pole));
    web.up = vec3_cross(web.pole, web.across);
    const float count = (float)shards_for(blow->what, blow->energy_j);
    web.rings = (int32_t)clampf(roundf(sqrtf(0.55f * count)), 2, RINGS_MAX);
    web.spokes = (int32_t)clampf(roundf(count / (float)web.rings), 4, SPOKES_MAX);
    return web;
}

/* where a spoke and a ring meet on the wall; ring 0 is the blow, web->rings the far side */
static Vec3 knot(const Web *web, int32_t ring, int32_t spoke, bool *out_open) {
    spoke %= web->spokes;
    const bool is_end = ring == 0 || ring == web->rings;
    const float moves = is_end ? 0 : CORNER_MOVES;
    const float r = (float)ring + moves * (2 * hash_unit(ring, spoke, web->seed) - 1);
    const float s = (float)spoke + moves * (2 * hash_unit(ring, spoke, web->seed + 1) - 1);
    const float away = PI_F * powf(clampf(r / (float)web->rings, 0, 1), 1.35f);
    const float turn = TAU_F * s / (float)web->spokes;
    const Vec3 side = vec3_add(vec3_scale(web->across, cosf(turn)),
                               vec3_scale(web->up, sinf(turn)));
    const Vec3 way =
        vec3_add(vec3_scale(web->pole, cosf(away)), vec3_scale(side, sinf(away)));
    return jar_wall_at(web->blow->what, way, out_open);
}

/* of a thin sheet: two triangles, each as heavy as a third of it in the middle of each edge */
static void weigh(Shard *shard, float mass_kg) {
    static const int32_t EDGE[6][2] = { { 0, 1 }, { 1, 2 }, { 2, 0 },
                                        { 1, 3 }, { 3, 2 }, { 2, 1 } };
    float spread[3][3] = { { 0 } };
    for (int32_t i = 0; i < 6; i++) {
        const Vec3 p = vec3_lerp(shard->corner[EDGE[i][0]], shard->corner[EDGE[i][1]], 0.5f);
        const float at[3] = { p.x, p.y, p.z };
        for (int32_t n = 0; n < 9; n++) {
            spread[n / 3][n % 3] += mass_kg / 6 * at[n / 3] * at[n % 3];
        }
    }
    const float thick = mass_kg * WALL_M * WALL_M / 12;
    const float all = spread[0][0] + spread[1][1] + spread[2][2] + 2 * thick;
    Vec3 inertia[3];
    for (int32_t i = 0; i < 3; i++) {
        inertia[i] = (Vec3){ (i == 0 ? all : 0) - spread[i][0], (i == 1 ? all : 0) - spread[i][1],
                             (i == 2 ? all : 0) - spread[i][2] };
    }
    const float per_det = 1 / vec3_dot(inertia[0], vec3_cross(inertia[1], inertia[2]));
    for (int32_t i = 0; i < 3; i++) {
        shard->turns[i] =
            vec3_scale(vec3_cross(inertia[(i + 1) % 3], inertia[(i + 2) % 3]), per_det);
    }
    shard->mass_kg = mass_kg;
}

/* false: it would lie in the open mouth, or is only dust */
static bool cut_out(const Web *web, int32_t ring, int32_t spoke, Shard *out, Vec3 *out_middle) {
    static const int32_t NEXT[4][2] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 } };
    const float half_tall = 0.5f * web->blow->what->tall_m;
    Vec3 outer[4], middle = { 0, 0, 0 };
    int32_t open = 0;
    for (int32_t k = 0; k < 4; k++) {
        bool is_open;
        outer[k] = knot(web, ring + NEXT[k][0], spoke + NEXT[k][1], &is_open);
        middle = vec3_add(middle, vec3_scale(outer[k], 0.25f));
        open += is_open;
    }
    const float area_m2 = 0.5f * (vec3_len(vec3_cross(vec3_sub(outer[1], outer[0]),
                                                      vec3_sub(outer[2], outer[0]))) +
                                  vec3_len(vec3_cross(vec3_sub(outer[1], outer[3]),
                                                      vec3_sub(outer[2], outer[3]))));
    bool is_open;
    const Vec3 bulge = jar_wall_at(web->blow->what, vec3_norm(middle), &is_open);
    if (open == 4 || is_open || area_m2 < 4e-4f) {
        return false;
    }
    *out = (Shard){ .axes = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
                    .glaze = 0.45f * (middle.z / half_tall * 0.5f + 0.5f),
                    .seed = hash2_u32(ring, spoke, web->seed + 2) };
    for (int32_t k = 0; k < 4; k++) {
        const float far_m = fmaxf(vec3_len(outer[k]), WALL_M);
        out->corner[k] = vec3_sub(outer[k], middle);
        out->corner[4 + k] =
            vec3_sub(vec3_scale(outer[k], 1 - WALL_M / far_m), middle);
    }
    out->corner[8] = vec3_sub(bulge, middle);
    for (int32_t k = 0; k < SHARD_CORNERS; k++) {
        out->reach_m = fmaxf(out->reach_m, vec3_len(out->corner[k]));
    }
    weigh(out, area_m2 * WALL_M * SHARDS_KG_PER_M3);
    *out_middle = middle;
    return true;
}

/* Near the blow the wall is driven in along its way; water throws the rest outwards, the faster the
 * deeper under its surface; a dry jar only falls open. */
static Vec3 thrown_at(const Web *web, const Shard *shard, Vec3 middle, float driven_mps) {
    const ShardsBlow *blow = web->blow;
    const float off_m = vec3_len(vec3_sub(vec3_add(blow->middle, middle), blow->at));
    const float under_m = blow->water_m - (middle.z + 0.5f * blow->what->tall_m);
    const float out_mps = under_m > 0 ? WATER_THROWS * sqrtf(2 * GRAVITY_MPS2 * under_m) : 0;
    const Vec3 out = vec3_norm(middle);
    const float uneven = lerpf(0.6f, 1.4f, unit_from_u32(hash_u32(shard->seed)));
    const Vec3 goes = vec3_scale(out, (out_mps + DRY_FALLS_OUT_MPS) * uneven);
    return vec3_add(goes, vec3_scale(blow->way, driven_mps * uneven * expf(-off_m / DRIVEN_M)));
}

int32_t shards_break(Shards *shards, const ShardsBlow *blow) {
    if (shards->made == 0) {
        shards->origin = blow->middle;
    }
    const Web web = web_of(blow, hash_u32(shards->made * 7 + 77));
    /* 2 kg of the wall go along with the blow */
    const float driven_mps = fminf(sqrtf(2 * FLIES_SHARE * blow->energy_j / 2), FASTEST_MPS);
    int32_t count = 0;
    for (int32_t i = 0; i < web.rings * web.spokes; i++) {
        Shard shard;
        Vec3 middle;
        if (!cut_out(&web, i / web.spokes, i % web.spokes, &shard, &middle)) {
            continue;
        }
        shard.at = shard.was_at = vec3_add(vec3_sub(blow->middle, shards->origin), middle);
        shard.was_axes = shard.axes;
        shard.vel_mps = thrown_at(&web, &shard, middle, driven_mps);
        const Vec3 tumbles = { hash_unit(i, 1, web.seed) - 0.5f, hash_unit(i, 2, web.seed) - 0.5f,
                               hash_unit(i, 3, web.seed) - 0.5f };
        const float turning = shard.mass_kg * shard.reach_m * vec3_len(shard.vel_mps);
        shard.momentum = vec3_scale(tumbles, 0.35f * turning);
        shards->all[shards->made++ % SHARDS_MAX] = shard;
        count++;
    }
    return count;
}

static Vec3 along(const Shard *shard, Vec3 v) {
    return (Vec3){ vec3_dot(shard->axes.fwd, v), vec3_dot(shard->axes.left, v),
                   vec3_dot(shard->axes.up, v) };
}

static Vec3 spin_of(const Shard *shard, Vec3 momentum) {
    const Vec3 m = along(shard, momentum);
    return body_axes_vector(&shard->axes,
                            (Vec3){ vec3_dot(shard->turns[0], m), vec3_dot(shard->turns[1], m),
                                    vec3_dot(shard->turns[2], m) });
}

static float per_ns_of(const Shard *shard, Vec3 arm, Vec3 way) {
    return 1 / shard->mass_kg +
           vec3_dot(way, vec3_cross(spin_of(shard, vec3_cross(arm, way)), arm));
}

static Vec3 slip_of(const Shard *shard, const Touch *touch) {
    const Vec3 turns = vec3_cross(spin_of(shard, shard->momentum), touch->arm);
    return vec3_sub(vec3_add(shard->vel_mps, turns), touch->moves_mps);
}

static void give(Shard *shard, Vec3 arm, Vec3 impulse_ns) {
    shard->vel_mps = vec3_add(shard->vel_mps, vec3_scale(impulse_ns, 1 / shard->mass_kg));
    shard->momentum = vec3_add(shard->momentum, vec3_cross(arm, impulse_ns));
}

typedef struct {
    Vec3 arm, normal, moves_mps;
    float depth_m;
    const SurfaceProps *on;
} Meeting;

static void add_touch(Touches *touches, const Shard *shard, const Meeting *met, float dt_s) {
    if (met->depth_m <= 0 || touches->count == TOUCHES_MAX) {
        return;
    }
    Touch *touch = &touches->all[touches->count++];
    *touch = (Touch){ .arm = met->arm, .normal = met->normal, .moves_mps = met->moves_mps };
    touch->friction = fminf(met->on->friction, SURFACE_CLAY.friction);
    touch->per_ns = per_ns_of(shard, met->arm, met->normal);
    const float comes_mps = -vec3_dot(slip_of(shard, touch), met->normal);
    const float gives_back = fminf(met->on->restitution, SURFACE_CLAY.restitution);
    const float bounces = comes_mps > BODIES_REST_SPEED_MPS ? gives_back * comes_mps : 0;
    const float mends = MENDS_SHARE * fmaxf(met->depth_m - LETS_M, 0) / dt_s;
    touch->leaves_mps = fmaxf(bounces, fminf(mends, MENDS_MPS));
}

/* the push, the friction, and what the dent under it takes from its turning */
static void hold(Shard *shard, Touch *touch) {
    const float parts_mps = vec3_dot(slip_of(shard, touch), touch->normal);
    const float was_ns = touch->pushed_ns;
    touch->pushed_ns = fmaxf(was_ns + (touch->leaves_mps - parts_mps) / touch->per_ns, 0);
    give(shard, touch->arm, vec3_scale(touch->normal, touch->pushed_ns - was_ns));
    const Vec3 now = slip_of(shard, touch);
    const Vec3 slides = vec3_sub(now, vec3_scale(touch->normal, vec3_dot(now, touch->normal)));
    const float mps = vec3_len(slides);
    if (mps > 0) {
        const float per_ns = per_ns_of(shard, touch->arm, vec3_scale(slides, 1 / mps));
        const Vec3 held = vec3_sub(touch->held_ns, vec3_scale(slides, 1 / per_ns));
        const float most_ns = touch->friction * touch->pushed_ns, asks_ns = vec3_len(held);
        const Vec3 gets = asks_ns > most_ns ? vec3_scale(held, most_ns / asks_ns) : held;
        give(shard, touch->arm, vec3_sub(gets, touch->held_ns));
        touch->held_ns = gets;
    }
    const Vec3 spin = spin_of(shard, shard->momentum);
    const float radps = vec3_len(spin);
    if (radps > 0) {
        const Vec3 about = vec3_scale(spin, 1 / radps);
        const float per_turn = vec3_dot(about, spin_of(shard, about));
        const Vec3 asks = vec3_sub(touch->stilled, vec3_scale(spin, 1 / per_turn));
        const float most = DENT_M * touch->pushed_ns, long_asks = vec3_len(asks);
        const Vec3 gets = long_asks > most ? vec3_scale(asks, most / long_asks) : asks;
        shard->momentum = vec3_add(shard->momentum, vec3_sub(gets, touch->stilled));
        touch->stilled = gets;
    }
}

typedef struct { /* what one shard can meet in this step */
    TerrainSample land; /* PERF: a plane, for a shard is small */
    Vec2 land_at;
    Vec3 land_up;
    Shape shapes[SHAPES_MAX];
    int32_t shape_count;
} Near;

static Near near_of(const Shards *shards, const Shard *shard, const ShardsAround *around) {
    Near near = { .land_at = { shards->origin.x + shard->at.x, shards->origin.y + shard->at.y } };
    near.land = terrain_sample(around->terrain, near.land_at.x, near.land_at.y);
    near.land_up = vec3_norm((Vec3){ -near.land.slope_x, -near.land.slope_y, 1 });
    ColliderId ids[SHAPES_MAX];
    near.shape_count = colliders_query_circle(around->colliders, near.land_at,
                                              shard->reach_m + 0.1f, ids, SHAPES_MAX);
    for (int32_t i = 0; i < near.shape_count; i++) {
        near.shapes[i] = colliders_get(around->colliders, ids[i])->shape;
    }
    return near;
}

static void feel_foot(Touches *touches, const Shard *shard, const ShardsFoot *foot, Vec3 at,
                      Vec3 arm, float dt_s) {
    const Vec3 off = vec3_sub(at, foot->at);
    const float far_m = vec3_len(off);
    if (foot->radius_m > 0 && far_m < foot->radius_m && far_m > 1e-4f) {
        /* never down into the ground: a foot on a shard slides it away */
        const Vec3 out = vec3_norm((Vec3){ off.x, off.y, fmaxf(off.z, 0) + 1e-4f });
        add_touch(touches, shard,
                  &(Meeting){ arm, out, foot->mps, foot->radius_m - far_m, &SURFACE_WOOD }, dt_s);
    }
}

static float short_step(const Shards *shards, Shard *shard, const Near *near,
                        const ShardsAround *around, float dt_s) {
    shard->vel_mps.z -= GRAVITY_MPS2 * dt_s;
    Touches touches = { .count = 0 };
    for (int32_t i = 0; i < SHARD_CORNERS; i++) {
        const Vec3 arm = body_axes_vector(&shard->axes, shard->corner[i]);
        const Vec3 at = vec3_add(shards->origin, vec3_add(shard->at, arm));
        const float land_m = (float)near->land.height_m +
                             near->land.slope_x * (at.x - near->land_at.x) +
                             near->land.slope_y * (at.y - near->land_at.y);
        add_touch(&touches, shard,
                  &(Meeting){ arm, near->land_up, { 0, 0, 0 },
                              (land_m - at.z) * near->land_up.z, &SURFACE_SHORT_GRASS }, dt_s);
        for (int32_t k = 0; k < near->shape_count; k++) {
            const ShapeGap gap = shape_gap(&near->shapes[k], at);
            if (gap.gap_m > -0.08f) { /* deeper it was in it from the start: it may leave */
                add_touch(&touches, shard,
                          &(Meeting){ arm, gap.normal, { 0, 0, 0 }, -gap.gap_m,
                                      &SURFACE_HARD_SOIL }, dt_s);
            }
        }
        for (int32_t k = 0; k < SHARDS_FEET; k++) {
            feel_foot(&touches, shard, &around->feet[k], at, arm, dt_s);
        }
    }
    float met_ns = 0;
    for (int32_t i = 0; i < ROUNDS * touches.count; i++) {
        hold(shard, &touches.all[i % touches.count]);
    }
    for (int32_t i = 0; i < touches.count; i++) {
        met_ns = fmaxf(met_ns, touches.all[i].pushed_ns);
    }
    shard->at = vec3_add(shard->at, vec3_scale(shard->vel_mps, dt_s));
    const Vec3 by = vec3_scale(spin_of(shard, shard->momentum), dt_s);
    shard->axes =
        body_axes_from(rotation_apply(by, shard->axes.left), rotation_apply(by, shard->axes.up));
    return met_ns;
}

static bool is_kicked(const Shards *shards, const Shard *shard, const ShardsAround *around) {
    bool is = false;
    for (int32_t k = 0; k < SHARDS_FEET; k++) {
        const ShardsFoot *foot = &around->feet[k];
        const Vec3 off = vec3_sub(vec3_add(shards->origin, shard->at), foot->at);
        is = is || (foot->radius_m > 0 && vec3_len(foot->mps) > WAKES_MPS &&
                    vec3_len(off) < shard->reach_m + WAKES_M);
    }
    return is;
}

void shards_step(Shards *shards, const ShardsAround *around, float dt_s) {
    shards->lands = (ShardsLanding){ .hardest_ns = 0 };
    for (int32_t i = 0; i < shards_count(shards); i++) {
        Shard *shard = &shards->all[i];
        shard->was_at = shard->at;
        shard->was_axes = shard->axes;
        if (shard->is_asleep && !is_kicked(shards, shard, around)) {
            continue;
        }
        shard->is_asleep = false;
        const Near near = near_of(shards, shard, around);
        float met_ns = 0;
        for (int32_t k = 0; k < SHORT_STEPS; k++) {
            met_ns = fmaxf(met_ns, short_step(shards, shard, &near, around, dt_s / SHORT_STEPS));
        }
        /* what only carries its weight is no landing */
        met_ns = fmaxf(met_ns - 2 * shard->mass_kg * GRAVITY_MPS2 * dt_s, 0);
        shards->lands.all_ns += met_ns;
        if (met_ns > shards->lands.hardest_ns) {
            shards->lands.hardest_ns = met_ns;
            shards->lands.at_m = vec3_add(shards->origin, shard->at);
        }
        const bool is_still = vec3_len(shard->vel_mps) < STILL_MPS &&
                              vec3_len(spin_of(shard, shard->momentum)) < STILL_RADPS;
        shard->still_steps = is_still ? shard->still_steps + 1 : 0;
        if (shard->still_steps > SLEEPS_STEPS) {
            shard->is_asleep = true;
            shard->vel_mps = shard->momentum = (Vec3){ 0, 0, 0 };
        }
    }
}

uint32_t shards_hash(uint32_t hash, const Shards *shards) {
    for (int32_t i = 0; i < shards_count(shards); i++) {
        const Shard *shard = &shards->all[i];
        const Vec3 now[] = { shard->at, shard->vel_mps, shard->momentum, shard->axes.up,
                             shard->axes.left };
        hash = fnv1a_bytes(hash, now, sizeof now);
    }
    return hash;
}
