/* scene lane: a corner of a village by night, for the 3D picture: a house with lit paper doors,
 * lanterns, a pine and a pond among short grass. The sim knows its colliders only. */
#include <math.h>

#include "lane_set.h"
#include "scene_list.h"

#define NIGHT_DAY \
    200 /* the moon is past its last quarter: the lamps have the night to themselves */
#define NIGHT_S (22.5 * 3600)
#define GRASS_CM 30
#define FULL_COVER 235
#define BREEZE_MPS { 1.6f, 0.5f }

static void setup(Sim *sim);
static void sow(Sim *sim);
static void add_covers(Sim *sim, float ground_m);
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
    colliders_add(&sim->colliders, &house, &SURFACE_HARD_SOIL);
    colliders_add(&sim->colliders, &pine, &SURFACE_HARD_SOIL);
    colliders_add(&sim->colliders, &lantern, &SURFACE_HARD_SOIL);
    add_covers(sim, ground);
    sow(sim);
    wind_set_mean(&sim->wind, (Vec2)BREEZE_MPS);
    sim_set_calendar(sim, NIGHT_DAY, NIGHT_S);
}

/* What keeps the rain off, as lane_set.c builds it: the roof with its eaves, the crown of the pine
 * in five cushions. */
static void add_covers(Sim *sim, float ground_m) {
    const Vec2 at = LANE_AT_M;
    const float middle_x = 0.5f * (LANE_HOUSE_WEST_M + LANE_HOUSE_EAST_M);
    const float ridge_y = 0.5f * (LANE_HOUSE_SOUTH_M + LANE_HOUSE_NORTH_M);
    const Vec2 slope = { 0.5f * (LANE_HOUSE_EAST_M - LANE_HOUSE_WEST_M) + 0.75f,
                         0.5f * (ridge_y - LANE_HOUSE_SOUTH_M + 0.55f) };
    static const RainCover CROWN[] = {
        { { 0.3f, 0.25f }, { 0.9f, 0.7f }, 3.75f, 0.9f, { 0, 0 }, true, RAIN_ON_LEAVES, 0 },
        { { 1.15f, -0.15f }, { 0.75f, 0.75f }, 3.1f, 0.4f, { 0, 0 }, true, RAIN_ON_LEAVES, 0 },
        { { -1.25f, -0.1f }, { 0.85f, 0.85f }, 2.6f, 0.4f, { 0, 0 }, true, RAIN_ON_LEAVES, 0 },
        { { 0.6f, 0 }, { 0.85f, 1.4f }, 2.65f, 0.5f, { 0, 0 }, true, RAIN_ON_LEAVES, 0 },
        { { -1.35f, -0.1f }, { 0.75f, 1.4f }, 2.05f, 0.4f, { 0, 0 }, true, RAIN_ON_LEAVES, 0 },
    };
    for (int32_t side = -1; side <= 1; side += 2) {
        const RainCover roof = { { at.x + middle_x, at.y + ridge_y + (float)side * slope.y },
                                 slope,
                                 ground_m + 3.45f,
                                 0.35f,
                                 { 0, (float)-side * 0.8f / slope.y },
                                 false,
                                 RAIN_ON_ROOF,
                                 0 };
        (void)rain_add_cover(&sim->rain, &roof);
    }
    const RainCover veranda = { { at.x + middle_x, at.y + LANE_HOUSE_SOUTH_M - LANE_DECK_M / 2 },
                                { slope.x - 0.75f, LANE_DECK_M / 2 },
                                ground_m + 0.45f,
                                0.1f,
                                { 0, 0 },
                                false,
                                RAIN_ON_SOLID,
                                0 };
    (void)rain_add_cover(&sim->rain, &veranda);
    for (size_t i = 0; i < sizeof CROWN / sizeof CROWN[0]; i++) {
        RainCover cushion = CROWN[i];
        cushion.at.x += at.x + LANE_PINE_M.x;
        cushion.at.y += at.y + LANE_PINE_M.y;
        cushion.top_m += ground_m;
        (void)rain_add_cover(&sim->rain, &cushion);
    }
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
        bare = fmaxf(bare, 0.72f - vec2_len(away));
    }
    return bare;
}
