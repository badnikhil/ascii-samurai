/* scene sakura: an avenue of old cherries in full bloom along a canal, with an arched bridge and
 * stone lanterns. A path runs under the branches on the north bank. */
#include <math.h>
#include <stdio.h>

#include "hash.h"
#include "lane_garden.h"
#include "scene_list.h"
#include "set_build.h"

/* metres from the middle of the scene; the canal runs from west to east */
#define MIDDLE_M { 64.0f, 64.0f }
#define CANAL_HALF_M 2.6f
#define CANAL_LONG_M 62.0f /* a very long pond: its ends lie outside the picture */
#define CANAL_DEEP_M 0.7f
#define WATER_UNDER_M 0.05f /* the edge, as WATER_M in common.glsl */
#define PATH_Y_M 5.9f
#define PATH_HALF_M 1.05f
#define BRIDGE_X_M -9.0f
#define BRIDGE_HALF_M 0.95f /* half as wide */
#define BRIDGE_REACH_M 3.9f /* from the middle of the water to its end */
#define BRIDGE_UP_M 0.95f
#define BRIDGE_STEPS 22 /* so low each that she walks over it as over a slope */
#define BLOOM_DAY 97
#define MORNING_S (8.6 * 3600)
#define AFTERNOON_S (17.7 * 3600)
#define NIGHT_S (20.5 * 3600)
#define BREEZE_MPS { 3.2f, 1.2f }
#define GUST_FROM_M 12.0f
#define LAWN_CM 9
#define EDGE_M 0.13f /* the stones of the banks: higher than she steps */

typedef struct { /* a row of trees: its line, where it begins, and how it leans to the water */
    Vec2 from_m;
    float apart_m, leans_m, crown_from_m;
    float size; /* 1: an old tree */
    int32_t count;
    bool goes_north; /* across the canal, behind its end; the others go east */
    bool weeps;      /* one in WEEPING_EVERY; over the path they would hang into it */
} Row;
static const Row ROWS[] = {
    /* over the path and the water */
    { { -36.5f, 3.95f }, 6.6f, -1.3f, 2.5f, 1, 12, false, false },
    { { -37.0f, 8.4f }, 6.9f, -0.5f, 2.5f, 1, 11, false, false },
    { { -36.0f, -4.3f }, 6.8f, 1.2f, 2.5f, 1, 11, false, false },
    /* behind them */
    { { -37.0f, -10.5f }, 7.4f, 0, 2.2f, 1, 11, false, true },
    { { -37.0f, 15.0f }, 7.8f, 0, 2.2f, 1, 10, false, true },
    /* round it all; and low bushes, which hide where the lawn ends */
    { { -43.0f, -15.0f }, 5.2f, 0, 1.6f, 1, 8, true, false },
    { { 43.0f, -15.0f }, 5.2f, 0, 1.6f, 1, 8, true, false },
    { { -31.0f, 19.0f }, 2.5f, 0, 0, 0.36f, 25, false, false },
    { { -31.0f, -14.5f }, 2.5f, 0, 0, 0.36f, 25, false, false },
    { { -31.0f, -14.0f }, 2.5f, 0, 0, 0.36f, 14, true, false },
    { { 31.0f, -14.0f }, 2.5f, 0, 0, 0.36f, 14, true, false },
};
#define WEEPING_EVERY 3

#define LAMP_STRENGTH 4.0f /* it reaches up into the crowns */
#define LANTERNS 11
static const Vec2 LANTERNS_M[LANTERNS] = { { -26.6f, 7.5f },  { -20.6f, 4.35f }, { -14.8f, 7.5f },
                                           { -10.7f, 4.45f }, { -5.9f, 7.55f },  { 1.6f, 4.35f },
                                           { 8.4f, 7.5f },    { 15.0f, 4.35f },  { 21.5f, 7.5f },
                                           { -7.2f, -4.4f },  { 4.5f, -4.4f } };

static void setup(Sim *sim);
static void plant(Sim *sim, Vec2 middle);
static void sow(Sim *sim, Vec2 middle);
static void add_bridge(Sim *sim, Vec3 at);
static void add_banks(Sim *sim, Vec3 at);
static void dress(LookSet *set);
static void dress_bridge(LookSet *set);
static void dress_shore(LookSet *set);
static float bridge_up_m(float y_m);
static bool paved_at(Vec2 at_m, FootingKind *out_kind);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_sakura = {
    .name = "sakura",
    .summary = "cherries in bloom along a canal, a bridge, lanterns; best with --view world",
    .setup = setup,
    .places = { { "on the path", { 64.0f, 64.0f + PATH_Y_M } },
                { "on the bridge", { 64.0f + BRIDGE_X_M, 64.0f } },
                { "south bank", { 60.0f, 57.0f } } },
    .seen_from = { 14, 7, 9 },
    .on_key = on_key,
    .key_names = { "a gust", "morning", "golden hour", "night" },
    .dress = dress,
    .paved_at = paved_at,
};

static void setup(Sim *sim) {
    const Vec2 middle = MIDDLE_M;
    const float ground_m = terrain_height(&sim->terrain, middle.x, middle.y);
    for (int32_t i = 0; i < LANTERNS; i++) {
        const Vec2 foot = vec2_add(middle, LANTERNS_M[i]);
        const Shape post = shape_post((Vec3){ foot.x, foot.y, ground_m }, 0.3f, 1.5f);
        colliders_add(&sim->colliders, &post, &SURFACE_STONE);
    }
    add_bridge(sim, (Vec3){ middle.x, middle.y, ground_m });
    add_banks(sim, (Vec3){ middle.x, middle.y, ground_m });
    plant(sim, middle);
    sow(sim, middle);
    koi_live_in(&sim->koi, (KoiPond){ .middle_m = middle,
                                      .half_m = { CANAL_LONG_M, CANAL_HALF_M },
                                      .surface_m = ground_m - WATER_UNDER_M,
                                      .deep_m = CANAL_DEEP_M });
    sim->hero_has_hat = true;
    wind_set_mean(&sim->wind, (Vec2)BREEZE_MPS);
    sim_set_calendar(sim, BLOOM_DAY, MORNING_S);
}

static void on_key(Sim *sim, int32_t key) {
    static const double HOURS_S[] = { 0, MORNING_S, AFTERNOON_S, NIGHT_S };
    if (key == 0) {
        wind_send_front(&sim->wind, GUST_FROM_M);
    } else {
        sim_set_calendar(sim, BLOOM_DAY, HOURS_S[key]);
    }
}

static void plant(Sim *sim, Vec2 middle) {
    for (size_t r = 0; r < sizeof ROWS / sizeof ROWS[0]; r++) {
        for (int32_t i = 0; i < ROWS[r].count; i++) {
            const uint32_t seed = hash2_u32(i, (int32_t)r, 77);
            const float along_m =
                ROWS[r].apart_m * ((float)i + 0.4f * (hash_unit(0, 0, seed) - 0.5f));
            const float aside_m = 0.6f * (hash_unit(1, 0, seed) - 0.5f);
            const Vec2 off =
                vec2_add(ROWS[r].from_m, ROWS[r].goes_north ? (Vec2){ aside_m, along_m }
                                                            : (Vec2){ along_m, aside_m });
            const Vec2 at = vec2_add(middle, off);
            const bool weeps = ROWS[r].weeps && i % WEEPING_EVERY == 1;
            const float old = hash_unit(2, 0, seed);
            const Tree tree = { .foot = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) },
                                .height_m = ROWS[r].size * lerpf(6.2f, 7.6f, old),
                                .trunk_m = ROWS[r].size * lerpf(0.21f, 0.30f, old),
                                .crown_m = ROWS[r].size * lerpf(3.7f, 4.5f, old),
                                .crown_base_m = ROWS[r].crown_from_m + 0.4f * hash_unit(3, 0, seed),
                                .seed = seed,
                                .kind = weeps ? TREE_WEEPING : TREE_CHERRY,
                                .leans_m = { 0, ROWS[r].leans_m *
                                                    lerpf(0.6f, 1.4f, hash_unit(4, 0, seed)) } };
            const bool in_the_way =
                fabsf(off.x - BRIDGE_X_M) < BRIDGE_HALF_M + 0.8f && fabsf(off.y) < PATH_Y_M;
            if (!in_the_way && fabsf(off.y) > CANAL_HALF_M + 0.6f) {
                trees_add(&sim->trees, &tree);
            }
        }
    }
    if (!trees_settle(&sim->trees, &sim->colliders)) {
        fprintf(stderr, "scene sakura: not every tree is solid\n");
    }
}

/* a mown lawn, and the bare path with a way to the bridge */
static void sow(Sim *sim, Vec2 middle) {
    Grass *grass = &sim->grass;
    const GroundGrid *grid = grass->grid;
    for (int32_t cell = 0; cell < grid->rows * grid->cols; cell++) {
        const float x = ((float)(cell % grid->cols + grid->origin_ix) + 0.5f) * GROUND_CELL_M;
        const float y = ((float)(cell / grid->cols + grid->origin_iy) + 0.5f) * GROUND_CELL_M;
        const Vec2 at = { x - middle.x, y - middle.y };
        const float winds_m = 0.18f * sinf(0.7f * at.x) + 0.1f * sinf(1.9f * at.x + 1);
        const bool on_path = fabsf(at.y - PATH_Y_M - winds_m) < PATH_HALF_M;
        const bool to_bridge =
            fabsf(at.x - BRIDGE_X_M) < 0.9f && at.y > CANAL_HALF_M && at.y < PATH_Y_M;
        const bool behind_bushes = fabsf(at.x) > 32 || at.y > 20 || at.y < -15.5f;
        if (on_path || to_bridge || behind_bushes || fabsf(at.y) < CANAL_HALF_M + 0.3f) {
            grass_make_bare(grass, cell);
            continue;
        }
        grass->species[cell] = GRASS_ZOYSIA;
        grass->cover[cell] = 140;
        grass->length_cm[cell] = grass->max_length_cm[cell] = LAWN_CM;
    }
    grass->is_sown = true;
    grass_fields_changed(grass);
}

static float bridge_up_m(float y_m) {
    const float share = clampf(y_m / BRIDGE_REACH_M, -1, 1);
    return BRIDGE_UP_M * (1 - share * share);
}

/* slabs over each other, each a little shorter */
static void add_bridge(Sim *sim, Vec3 at) {
    for (int32_t i = 1; i <= BRIDGE_STEPS; i++) {
        const float up_m = BRIDGE_UP_M * (float)i / BRIDGE_STEPS;
        const float reach_m = BRIDGE_REACH_M * sqrtf(1 - ((float)i - 0.5f) / BRIDGE_STEPS);
        const Shape slab = shape_wall((Vec3){ at.x + BRIDGE_X_M, at.y, at.z },
                                      (Vec2){ BRIDGE_HALF_M, reach_m }, up_m);
        colliders_add(&sim->colliders, &slab, &SURFACE_WOOD);
    }
    for (int32_t side = -1; side <= 1; side += 2) {
        const Shape rail = shape_wall(
            (Vec3){ at.x + BRIDGE_X_M + (float)side * (BRIDGE_HALF_M + 0.05f), at.y, at.z },
            (Vec2){ 0.05f, 0.8f * BRIDGE_REACH_M }, BRIDGE_UP_M + 0.7f);
        colliders_add(&sim->colliders, &rail, &SURFACE_WOOD);
    }
}

/* along the water, open at the bridge */
static void add_banks(Sim *sim, Vec3 at) {
    const float west = -CANAL_LONG_M, east = CANAL_LONG_M;
    const float ends[] = { west, BRIDGE_X_M - BRIDGE_HALF_M, BRIDGE_X_M + BRIDGE_HALF_M, east };
    for (int32_t i = 0; i < 4; i++) {
        const float from = ends[i / 2 * 2], to = ends[i / 2 * 2 + 1];
        const float y = (i % 2 ? 1.0f : -1.0f) * (CANAL_HALF_M + 0.1f);
        const Shape edge = shape_wall((Vec3){ at.x + 0.5f * (from + to), at.y + y, at.z },
                                      (Vec2){ 0.5f * (to - from), 0.1f }, EDGE_M);
        colliders_add(&sim->colliders, &edge, &SURFACE_STONE);
    }
}

static void dress(LookSet *set) {
    const Vec2 middle = MIDDLE_M;
    set->at = (Vec3){ middle.x, middle.y, 0 };
    set->pond = (Vec4){ 0, 0, CANAL_LONG_M, CANAL_HALF_M };
    dress_bridge(set);
    dress_shore(set);
    for (int32_t i = 0; i < LANTERNS; i++) {
        garden_stone_lantern(set, (Vec3){ LANTERNS_M[i].x, LANTERNS_M[i].y, 0 });
        set->lamps[set->lamp_count - 1].w = LAMP_STRENGTH;
        if (i % 3 != 0) { /* PERF: shadows of every third are enough */
            set->lamp[set->lamp_count - 1].kind = LAMP_PLAIN;
        }
    }
}

/* a beam that follows the arch: its middle so far from that of the bridge, and so high over the
 * planks; half its breadth and half its height */
static void dress_beam(LookSet *set, float x_m, float up_m, Vec2 half_m, const SetWeave *weave) {
    enum { RINGS = 15, ROUND = 4 };
    static const Vec2 CORNER[ROUND] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    Vec3 points[RINGS * ROUND];
    for (int32_t i = 0; i < RINGS * ROUND; i++) {
        const float y = BRIDGE_REACH_M * (2.0f * (float)(i / ROUND) / (RINGS - 1) - 1);
        const Vec2 corner = CORNER[i % ROUND];
        points[i] = (Vec3){ BRIDGE_X_M + x_m + corner.x * half_m.x, y,
                            bridge_up_m(y) + up_m + corner.y * half_m.y };
    }
    set_net(set, points, ROUND, RINGS, true, weave);
}

static void dress_bridge(LookSet *set) {
    static const SetWeave PLANKS = { "==-=", SET_WOOD, { 0.080f, 0.105f }, 1.5f, 0.25f };
    static const SetWeave RED = { "#=H%", SET_RED, { 0.046f, 0.062f }, 1.35f, 0.30f };
    static const SetWeave POST = { "H#|%", SET_RED, { 0.042f, 0.066f }, 1.35f, 0.30f };
    dress_beam(set, 0, -0.05f, (Vec2){ BRIDGE_HALF_M, 0.05f }, &PLANKS);
    for (int32_t side = -1; side <= 1; side += 2) {
        const float x = (float)side * (BRIDGE_HALF_M + 0.05f);
        dress_beam(set, x, -0.12f, (Vec2){ 0.06f, 0.13f }, &RED);
        dress_beam(set, x, 0.42f, (Vec2){ 0.03f, 0.035f }, &RED);
        dress_beam(set, x, 0.78f, (Vec2){ 0.05f, 0.045f }, &RED);
        for (int32_t i = 0; i < 7; i++) {
            static const Vec2 SHAFT[] = { { 0.02f, 1.02f },
                                          { 0.075f, 0.97f },
                                          { 0.05f, 0.90f },
                                          { 0.055f, 0.86f },
                                          { 0.055f, -0.2f } };
            const float y = BRIDGE_REACH_M * 0.94f * ((float)i / 3 - 1);
            set_turned(set, (Vec3){ BRIDGE_X_M + x, y, bridge_up_m(y) }, SHAFT, 5, 6, &POST);
        }
    }
}

/* how far from the middle the water ends there, as pond_at in common.glsl has it */
static float shore_y_m(float x_m, float side) {
    const float turn = atan2f(side, x_m / CANAL_LONG_M);
    const float out = 1 - 0.07f * sinf(3 * turn + 1) - 0.04f * sinf(5 * turn);
    return side * CANAL_HALF_M *
           sqrtf(fmaxf(out * out - x_m * x_m / (CANAL_LONG_M * CANAL_LONG_M), 0));
}

/* field stones along both banks, in groups */
static void dress_shore(LookSet *set) {
    int32_t nth = 0;
    for (float x = -34; x < 34; nth++) {
        const float half = 0.16f + 0.26f * powf(hash_unit(nth, 0, 78), 1.5f);
        const float side = nth % 2 ? 1 : -1;
        if (hash_unit(nth / 9, 1, 78) < 0.75f) {
            const float y = shore_y_m(x, side) + side * 0.10f;
            garden_flat_stone(set, (Vec3){ x, y, -0.02f },
                              (Vec3){ half, 0.7f * half, 0.07f + 0.06f * hash_unit(nth, 2, 78) },
                              1000 + nth);
        }
        x += 1.05f * half;
    }
}

static bool paved_at(Vec2 at_m, FootingKind *out_kind) {
    const Vec2 at = vec2_sub(at_m, (Vec2)MIDDLE_M);
    if (fabsf(at.x - BRIDGE_X_M) < BRIDGE_HALF_M && fabsf(at.y) < BRIDGE_REACH_M) {
        *out_kind = FOOTING_WOOD;
        return true;
    }
    if (fabsf(at.y) < CANAL_HALF_M) {
        *out_kind = FOOTING_WATER;
        return true;
    }
    return false;
}
