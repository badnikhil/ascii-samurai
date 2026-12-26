/* scene lane: a corner of a village by night, for the 3D picture: a house with lit paper doors,
 * lanterns, a pine and a pond among short grass. The sim knows its colliders only. */
#include <math.h>

#include "lane_garden.h"
#include "lane_house.h"
#include "lane_room.h"
#include "scene_lane.h"
#include "scene_list.h"

#define NIGHT_DAY \
    200 /* the moon is past its last quarter: the lamps have the night to themselves */
#define NIGHT_S (22.5 * 3600)
#define GRASS_CM 30
#define FULL_COVER 235
#define WATER_UNDER_M 0.05f /* the edge, as WATER_M in common.glsl */
#define BREEZE_MPS { 1.6f, 0.5f }

static void setup(Sim *sim);
static void add_house(Sim *sim, Vec3 at);
static Shape box_of(Vec4 sides, float low_m, float high_m);
static void fence_in(Sim *sim, Vec3 at);
static void sow(Sim *sim);
static void add_covers(Sim *sim, float ground_m);
static void set_up_knocker(Sim *sim, Vec3 at);
static float bare_at(Vec2 at_m);

const SceneDef scene_lane = {
    .name = "lane",
    .summary =
        "a house with lit doors, lanterns, a pine and a pond by night; best with --view world",
    .setup = setup,
    .places = { { "by the pond", LANE_AT_M } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
    .dress = lane_dress,
    .paved_at = scene_lane_paved_at,
};

static void setup(Sim *sim) {
    scene_lane_setup(sim);
    house_set_door(&sim->house, sim->house.plan.runs_m, &sim->colliders); /* it stands open */
}

void scene_lane_setup(Sim *sim) {
    const Vec2 at = LANE_AT_M;
    const float ground = terrain_height(&sim->terrain, at.x, at.y);
    const float west = LANE_HOUSE_WEST_M, east = LANE_HOUSE_EAST_M;
    const float south = LANE_HOUSE_SOUTH_M;
    const Shape veranda =
        shape_wall((Vec3){ at.x + 0.5f * (west + east), at.y + south - 0.5f * LANE_DECK_M, ground },
                   (Vec2){ 0.5f * (east - west), 0.5f * LANE_DECK_M }, LANE_FLOOR_M);
    const Shape pine =
        shape_post((Vec3){ at.x + LANE_PINE_M.x, at.y + LANE_PINE_M.y, ground }, 0.2f, 3.0f);
    const Shape lantern =
        shape_post((Vec3){ at.x + LANE_LANTERN_M.x, at.y + LANE_LANTERN_M.y, ground }, 0.3f, 1.5f);
    fence_in(sim, (Vec3){ at.x, at.y, ground });
    add_house(sim, (Vec3){ at.x, at.y, ground });
    colliders_add(&sim->colliders, &veranda, &SURFACE_WOOD);
    for (int32_t i = 0; i <= LANE_HOUSE_BAYS; i++) {
        if (lane_house_has_post(i)) {
            const Vec3 foot = { at.x + lane_house_post_x(i), at.y + LANE_POST_Y_M, ground };
            const Shape post = shape_post(foot, 0.5f * LANE_POST_M, LANE_EAVE_M);
            colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
        }
    }
    colliders_add(&sim->colliders, &pine, &SURFACE_WOOD);
    colliders_add(&sim->colliders, &lantern, &SURFACE_STONE);
    add_covers(sim, ground);
    sow(sim);
    const Vec4 pond = LANE_POND_M;
    KoiPond water = { .middle_m = { at.x + pond.x, at.y + pond.y },
                      .half_m = { pond.z, pond.w },
                      .surface_m = ground - WATER_UNDER_M,
                      .deep_m = LANE_POND_DEEP_M };
    for (int32_t i = 0; i < LANE_ROCKS; i++) {
        const Vec4 rock = LANE_ROCKS_M[i];
        water.rocks[i] = (Vec3){ at.x + rock.x, at.y + rock.y, rock.z };
    }
    koi_live_in(&sim->koi, water);
    set_up_knocker(sim, (Vec3){ at.x, at.y, ground });
    wind_set_mean(&sim->wind, (Vec2)BREEZE_MPS);
    sim_set_calendar(sim, NIGHT_DAY, NIGHT_S);
}

/* she walks round its frame, not through it; its stone is as low as those of the shore */
static void set_up_knocker(Sim *sim, Vec3 at) {
    const Vec3 foot = vec3_add(at, (Vec3)LANE_KNOCKER_M);
    const Shape frame = shape_post(foot, 0.13f, KNOCKER_AXLE_UP_M);
    colliders_add(&sim->colliders, &frame, &SURFACE_WOOD);
    water_knocker_set_up(&sim->knocker, foot, (Vec2)LANE_KNOCKER_WAY, at.z - WATER_UNDER_M);
}

static Shape box_of(Vec4 sides, float low_m, float high_m) {
    return shape_wall((Vec3){ 0.5f * (sides.x + sides.z), 0.5f * (sides.y + sides.w), low_m },
                      (Vec2){ 0.5f * (sides.z - sides.x), 0.5f * (sides.w - sides.y) },
                      high_m - low_m);
}

/* Its floor, four walls with a gap for the door, what lies over them, and what stands inside. The
 * paper doors are as solid as the walls. at: the middle of the garden on the ground */
static void add_house(Sim *sim, Vec3 at) {
    const float west = LANE_HOUSE_WEST_M, east = LANE_HOUSE_EAST_M, thick = LANE_WALL_M;
    const float south = LANE_HOUSE_SOUTH_M, north = LANE_HOUSE_NORTH_M;
    const float gap_west = LANE_DOOR_M.x - 0.5f * LANE_DOOR_WIDE_M,
                gap_east = gap_west + LANE_DOOR_WIDE_M;
    const Vec2 fire = LANE_HEARTH_M;
    const float hot = LANE_HEARTH_HALF_M - 0.06f, floor = LANE_FLOOR_M, high = 2.7f;
    const struct {
        Vec4 sides;
        float low_m, high_m;
    } PARTS[] = {
        /* the ceiling first: whoever asks what is overhead finds a roof */
        { { west, south, east, north }, high, high + 0.05f },
        { { west, south, east, north }, 0, floor },
        { { west, north - thick, east, north }, 0, high },
        { { west, south, west + thick, north }, 0, high },
        { { east - thick, south, east, north }, 0, high },
        { { west, south, gap_west, south + thick }, 0, high },
        { { gap_east, south, east, south + thick }, 0, high },
        { { gap_west, south, gap_east, south + thick }, LANE_DOOR_TOP_M, high },
        /* the fire, the kettle and its hook */
        { { fire.x - hot, fire.y - hot, fire.x + hot, fire.y + hot }, 0, high },
    };
    for (size_t i = 0; i < sizeof PARTS / sizeof PARTS[0]; i++) {
        const Shape part =
            box_of(PARTS[i].sides, at.z + PARTS[i].low_m, at.z + PARTS[i].high_m);
        Shape there = part;
        there.at = vec2_add(part.at, (Vec2){ at.x, at.y });
        colliders_add(&sim->colliders, &there, &SURFACE_WOOD);
    }
    for (int32_t i = 0; i < LANE_THINGS; i++) { /* nobody walks over the bedding or the table */
        const LaneThing *thing = &LANE_THINGS_M[i];
        Shape there = box_of(thing->at, at.z, at.z + floor + fmaxf(thing->high_m, 0.6f));
        there.at = vec2_add(there.at, (Vec2){ at.x, at.y });
        colliders_add(&sim->colliders, &there, &SURFACE_WOOD);
    }
    const HousePlan plan = {
        .door = vec3_add(at, LANE_DOOR_M),
        .door_m = { LANE_DOOR_WIDE_M, LANE_DOOR_TOP_M - floor },
        .runs_m = LANE_DOOR_RUNS_M,
        .room = { at.x + west + thick, at.y + south + thick, at.x + east - thick,
                  at.y + north - thick },
        .hearth = { at.x + fire.x, at.y + fire.y },
        .seat_m = LANE_SEAT_M - SEIZA_STANDS_AHEAD_M,
    };
    house_build(&sim->house, &plan, &sim->colliders);
}

/* What keeps the rain off, as lane_house.c and lane_pine.c build it: the roof with its eaves, the
 * veranda, the nine clouds of the pine. */
static void add_covers(Sim *sim, float ground_m) {
    const float eave_m = 2.95f, ridge_m = 4.75f, eave_out_m = 0.70f, gable_out_m = 0.40f;
    const Vec2 at = LANE_AT_M;
    const float middle_x = 0.5f * (LANE_HOUSE_WEST_M + LANE_HOUSE_EAST_M);
    const float ridge_y = 0.5f * (LANE_HOUSE_SOUTH_M + LANE_HOUSE_NORTH_M);
    const Vec2 slope = { 0.5f * (LANE_HOUSE_EAST_M - LANE_HOUSE_WEST_M) + gable_out_m,
                         0.5f * (ridge_y - LANE_HOUSE_SOUTH_M + eave_out_m) };
    static const Vec4 CLOUDS[] = {
        /* x, y and the height of its top, half its breadth */
        { 0.50f, 0.15f, 3.90f, 0.75f },   { -1.25f, -0.10f, 2.70f, 0.85f },
        { -1.15f, -0.95f, 1.95f, 0.65f }, { -0.35f, 0.40f, 3.40f, 0.70f },
        { 0.55f, -0.65f, 2.60f, 0.70f },  { 1.15f, -0.15f, 3.20f, 0.75f },
        { -1.55f, 0.65f, 2.15f, 0.65f },  { 0.75f, 0.85f, 2.75f, 0.75f },
        { 1.35f, 0.25f, 2.15f, 0.60f }
    };
    for (int32_t side = -1; side <= 1; side += 2) {
        const RainCover roof = { { at.x + middle_x, at.y + ridge_y + (float)side * slope.y },
                                 slope,
                                 ground_m + 0.5f * (eave_m + ridge_m),
                                 0.35f,
                                 { 0, (float)-side * 0.5f * (ridge_m - eave_m) / slope.y },
                                 false,
                                 RAIN_ON_ROOF,
                                 0 };
        (void)rain_add_cover(&sim->rain, &roof);
    }
    const RainCover veranda = { { at.x + middle_x, at.y + LANE_HOUSE_SOUTH_M - LANE_DECK_M / 2 },
                                { slope.x - gable_out_m, LANE_DECK_M / 2 },
                                ground_m + 0.45f,
                                0.1f,
                                { 0, 0 },
                                false,
                                RAIN_ON_SOLID,
                                0 };
    (void)rain_add_cover(&sim->rain, &veranda);
    for (size_t i = 0; i < sizeof CLOUDS / sizeof CLOUDS[0]; i++) {
        const Vec4 cloud = CLOUDS[i];
        const RainCover crown = { .at = { at.x + LANE_PINE_M.x + cloud.x,
                                          at.y + LANE_PINE_M.y + cloud.y },
                                  .half_m = { cloud.w, 0.8f * cloud.w },
                                  .top_m = ground_m + cloud.z,
                                  .thick_m = 0.4f,
                                  .is_round = true,
                                  .surface = RAIN_ON_LEAVES };
        (void)rain_add_cover(&sim->rain, &crown);
    }
}

/* the solid things of the garden; at: its middle on the ground */
static void fence_in(Sim *sim, Vec3 at) {
    const float thick = 0.06f;
    for (int32_t i = 0; i < LANE_FENCES; i++) {
        const Vec4 line = LANE_FENCE_LINES[i];
        const Vec3 middle = { at.x + 0.5f * (line.x + line.z), at.y + 0.5f * (line.y + line.w),
                              at.z };
        const Vec2 half_m = { 0.5f * fabsf(line.z - line.x) + thick,
                              0.5f * fabsf(line.w - line.y) + thick };
        const Shape fence = shape_wall(middle, half_m, LANE_FENCE_M);
        colliders_add(&sim->colliders, &fence, &SURFACE_HARD_SOIL);
    }
    const Vec4 gate = LANE_GATE_POSTS;
    const Vec4 round[] = { { gate.x, gate.y, 0.12f, 2.0f }, { gate.z, gate.w, 0.12f, 2.0f } };
    for (int32_t i = 0; i < 2; i++) {
        const Shape post = shape_post((Vec3){ at.x + round[i].x, at.y + round[i].y, at.z },
                                      round[i].z, round[i].w);
        colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    }
    for (int32_t i = 0; i < LANE_ROCKS + LANE_SHRUBS; i++) {
        const Vec4 lump = i < LANE_ROCKS ? LANE_ROCKS_M[i] : LANE_SHRUBS_M[i - LANE_ROCKS];
        const Shape post =
            shape_post((Vec3){ at.x + lump.x, at.y + lump.y, at.z }, 0.85f * lump.z, lump.w);
        colliders_add(&sim->colliders, &post, i < LANE_ROCKS ? &SURFACE_STONE : &SURFACE_WOOD);
    }
    ShoreStone stones[LANE_SHORE_MAX];
    const int32_t count = lane_shore(stones);
    for (int32_t i = 0; i < count; i++) { /* so low that she steps onto them */
        const Vec3 size = stones[i].size;
        const Shape post = shape_post(vec3_add(at, stones[i].foot), sqrtf(size.x * size.y), size.z);
        colliders_add(&sim->colliders, &post, &SURFACE_STONE);
    }
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        const Vec4 flag = LANE_STONES[i];
        const Shape post = shape_post((Vec3){ at.x + flag.x, at.y + flag.y, at.z },
                                      sqrtf(flag.z * flag.w), LANE_FLAG_UP_M);
        colliders_add(&sim->colliders, &post, &SURFACE_STONE);
    }
    const Vec4 slab = LANE_STEP_M;
    const Shape step =
        shape_wall((Vec3){ at.x + 0.5f * (slab.x + slab.z), at.y + 0.5f * (slab.y + slab.w), at.z },
                   (Vec2){ 0.5f * (slab.z - slab.x), 0.5f * (slab.w - slab.y) }, LANE_STEP_UP_M);
    colliders_add(&sim->colliders, &step, &SURFACE_STONE);
}

static void sow(Sim *sim) {
    Grass *grass = &sim->grass;
    const GroundGrid *grid = grass->grid;
    const Vec2 middle = LANE_AT_M;
    for (int32_t iy = 0; iy < grid->rows; iy++) {
        for (int32_t ix = 0; ix < grid->cols; ix++) {
            const Vec2 at = { ((float)(ix + grid->origin_ix) + 0.5f) * GROUND_CELL_M - middle.x,
                              ((float)(iy + grid->origin_iy) + 0.5f) * GROUND_CELL_M - middle.y };
            const int32_t cell = ix + iy * grid->cols;
            if (bare_at(at) > 0) {
                grass_make_bare(grass, cell);
                continue;
            }
            grass->species[cell] = GRASS_ZOYSIA;
            grass->cover[cell] = FULL_COVER;
            grass->length_cm[cell] = grass->max_length_cm[cell] = GRASS_CM;
        }
    }
    grass->is_sown = true;
    grass_fields_changed(grass);
}

/* over 0 on the way of flat stones and round the house */
static float bare_at(Vec2 at_m) {
    const float x = clampf(at_m.x, LANE_HOUSE_WEST_M - 0.2f, LANE_HOUSE_EAST_M + 0.2f);
    const float y = clampf(at_m.y, LANE_HOUSE_SOUTH_M - LANE_DECK_M - 0.2f, LANE_HOUSE_NORTH_M);
    float bare = 0.25f - vec2_len((Vec2){ at_m.x - x, at_m.y - y });
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        const Vec2 away = { at_m.x - LANE_STONES[i].x, at_m.y - LANE_STONES[i].y };
        bare = fmaxf(bare, 0.86f - vec2_len(away));
    }
    return bare;
}

bool scene_lane_paved_at(Vec2 at_m, FootingKind *out_kind) {
    const Vec2 at = vec2_sub(at_m, (Vec2)LANE_AT_M);
    const Vec4 pond = LANE_POND_M;
    if (vec2_len((Vec2){ (at.x - pond.x) / pond.z, (at.y - pond.y) / pond.w }) < 1) {
        *out_kind = FOOTING_WATER;
        return true;
    }
    for (int32_t i = 0; i < LANE_FLAGS; i++) {
        const Vec4 stone = LANE_STONES[i];
        if (vec2_len((Vec2){ (at.x - stone.x) / stone.z, (at.y - stone.y) / stone.w }) < 1) {
            *out_kind = FOOTING_STONE;
            return true;
        }
    }
    return false;
}
