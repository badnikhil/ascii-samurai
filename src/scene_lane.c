/* scene lane: a corner of a village by night, for the 3D picture: a house with lit paper doors,
 * lanterns, a pine and a pond among short grass. The sim knows its colliders only. */
#include <math.h>

#include "lane_garden.h"
#include "lane_house.h"
#include "lane_set.h"
#include "scene_list.h"

#define NIGHT_DAY \
    200 /* the moon is past its last quarter: the lamps have the night to themselves */
#define NIGHT_S (22.5 * 3600)
#define GRASS_CM 30
#define FULL_COVER 235
#define BREEZE_MPS { 1.6f, 0.5f }

static void setup(Sim *sim);
static void fence_in(Sim *sim, Vec3 at);
static void sow(Sim *sim);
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
};

static void setup(Sim *sim) {
    const Vec2 at = LANE_AT_M;
    const float ground = terrain_height(&sim->terrain, at.x, at.y);
    const float west = LANE_HOUSE_WEST_M, east = LANE_HOUSE_EAST_M;
    const float south = LANE_HOUSE_SOUTH_M - LANE_DECK_M, north = LANE_HOUSE_NORTH_M;
    const Shape house =
        shape_wall((Vec3){ at.x + 0.5f * (west + east), at.y + 0.5f * (south + north), ground },
                   (Vec2){ 0.5f * (east - west), 0.5f * (north - south) }, 2.7f);
    const Shape pine =
        shape_post((Vec3){ at.x + LANE_PINE_M.x, at.y + LANE_PINE_M.y, ground }, 0.2f, 3.0f);
    const Shape lantern =
        shape_post((Vec3){ at.x + LANE_LANTERN_M.x, at.y + LANE_LANTERN_M.y, ground }, 0.3f, 1.5f);
    fence_in(sim, (Vec3){ at.x, at.y, ground });
    colliders_add(&sim->colliders, &house, &SURFACE_HARD_SOIL);
    colliders_add(&sim->colliders, &pine, &SURFACE_HARD_SOIL);
    colliders_add(&sim->colliders, &lantern, &SURFACE_HARD_SOIL);
    sow(sim);
    wind_set_mean(&sim->wind, (Vec2)BREEZE_MPS);
    sim_set_calendar(sim, NIGHT_DAY, NIGHT_S);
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
        colliders_add(&sim->colliders, &post, &SURFACE_HARD_SOIL);
    }
    for (int32_t i = 0; i < LANE_ROCKS + LANE_SHRUBS; i++) {
        const Vec4 lump = i < LANE_ROCKS ? LANE_ROCKS_M[i] : LANE_SHRUBS_M[i - LANE_ROCKS];
        const Shape post =
            shape_post((Vec3){ at.x + lump.x, at.y + lump.y, at.z }, 0.85f * lump.z, lump.w);
        colliders_add(&sim->colliders, &post, &SURFACE_HARD_SOIL);
    }
    ShoreStone stones[LANE_SHORE_MAX];
    const int32_t count = lane_shore(stones);
    for (int32_t i = 0; i < count; i++) { /* so low that she steps onto them */
        const Vec3 size = stones[i].size;
        const Shape post = shape_post(vec3_add(at, stones[i].foot), sqrtf(size.x * size.y), size.z);
        colliders_add(&sim->colliders, &post, &SURFACE_HARD_SOIL);
    }
    const Vec4 slab = LANE_STEP_M;
    const Shape step =
        shape_wall((Vec3){ at.x + 0.5f * (slab.x + slab.z), at.y + 0.5f * (slab.y + slab.w), at.z },
                   (Vec2){ 0.5f * (slab.z - slab.x), 0.5f * (slab.w - slab.y) }, LANE_STEP_UP_M);
    colliders_add(&sim->colliders, &step, &SURFACE_HARD_SOIL);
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
