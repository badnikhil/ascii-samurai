/* scene shadows: posts, stones, a wall and a hill on a bare patch of a meadow, to watch their
 * shadows through the day. */
#include "grass_sow.h"
#include "ground.h"
#include "scene_list.h"

#define START_X_M 72.0f
#define START_Y_M 52.0f
#define BARE_WEST_M 9.0f
#define BARE_EAST_M 9.0f
#define BARE_SOUTH_M 5.0f
#define BARE_NORTH_M 6.0f
#define STONE_CENTRE_RADIUS 0.7f /* in radii above the ground, so the stone sits partly in soil */
#define SOLSTICE_DAY 172
#define FULL_MOON_DAY 187
#define START_HOUR 16.5

typedef enum { PROP_POST, PROP_BALL, PROP_WALL } PropKind;

typedef struct {
    Vec2 centre_m;
    float height_m, radius_m;
} HillSpec;

typedef struct {
    PropKind kind;
    Vec2 offset_m; /* from the start: x east, y north (m) */
    Vec2 half_m;   /* wall half-size (m) */
    float radius_m, height_m;
} PropSpec;

static const HillSpec HILLS[] = {
    { { 44.0f, 64.0f }, 8.0f, 8.0f },
    { { 92.0f, 46.0f }, 1.2f, 5.0f },
};

static const PropSpec PROPS[] = {
    { PROP_POST, { 2.0f, 1.0f }, { 0, 0 }, 0.05f, 2.0f },
    { PROP_POST, { -4.5f, 3.0f }, { 0, 0 }, 0.12f, 5.0f },
    { PROP_BALL, { 4.0f, -1.2f }, { 0, 0 }, 0.5f, 0 },
    { PROP_BALL, { 5.0f, 0.4f }, { 0, 0 }, 0.3f, 0 },
    { PROP_BALL, { 3.6f, 0.2f }, { 0, 0 }, 0.2f, 0 },
    { PROP_WALL, { -3.0f, -2.5f }, { 1.5f, 0.1f }, 0, 1.2f },
};

static void setup(Sim *sim);
static void clear_grass(Sim *sim, Vec2 min, Vec2 max);
static Shape prop_shape(const PropSpec *prop, Vec3 foot);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_shadows = {
    .name = "shadows",
    .summary = "posts, stones, a wall and a hill, to watch their shadows through the day",
    .setup = setup,
    .script = scene_core_walk,
    .places = { { "start", { START_X_M, START_Y_M } },
                { "in the grass", { 84.0f, 60.0f } },
                { "under the hill", { 56.0f, 60.0f } },
                { "hill top", { 44.0f, 64.0f } } },
    .on_key = on_key,
    .key_names = { "sunrise", "noon", "sunset", "full moon" },
};

static void setup(Sim *sim) {
    for (size_t i = 0; i < sizeof HILLS / sizeof HILLS[0]; i++) {
        terrain_add_hill(&sim->terrain, HILLS[i].centre_m, HILLS[i].height_m, HILLS[i].radius_m);
    }
    grass_sow(&sim->grass, &sim->terrain);
    clear_grass(sim, (Vec2){ START_X_M - BARE_WEST_M, START_Y_M - BARE_SOUTH_M },
                (Vec2){ START_X_M + BARE_EAST_M, START_Y_M + BARE_NORTH_M });
    for (size_t i = 0; i < sizeof PROPS / sizeof PROPS[0]; i++) {
        Vec3 foot = { START_X_M + PROPS[i].offset_m.x, START_Y_M + PROPS[i].offset_m.y, 0 };
        foot.z = terrain_height(&sim->terrain, foot.x, foot.y);
        const Shape shape = prop_shape(&PROPS[i], foot);
        colliders_add_prop(&sim->colliders, &shape, &SURFACE_WOOD);
    }
    sim_set_calendar(sim, SOLSTICE_DAY, START_HOUR * CLOCK_HOUR_S);
}

static void clear_grass(Sim *sim, Vec2 min, Vec2 max) {
    const GroundRect rect = ground_prepare_write(&sim->ground, ground_rect_covering(min, max));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            const int32_t cell = ground_index(&sim->ground, ix, iy);
            sim->grass.species[cell] = 0;
            sim->grass.cover[cell] = 0;
            sim->grass.length_cm[cell] = 0;
            sim->grass.max_length_cm[cell] = 0;
        }
    }
    grass_fields_changed(&sim->grass);
}

static Shape prop_shape(const PropSpec *prop, Vec3 foot) {
    switch (prop->kind) {
    case PROP_POST: return shape_post(foot, prop->radius_m, prop->height_m);
    case PROP_BALL:
        foot.z += prop->radius_m * STONE_CENTRE_RADIUS;
        return shape_ball(foot, prop->radius_m);
    case PROP_WALL: return shape_wall(foot, prop->half_m, prop->height_m);
    }
    return (Shape){ 0 };
}

static void on_key(Sim *sim, int32_t key) {
    static const struct {
        int32_t day;
        double hour;
    } TIMES[SCENE_KEYS] = {
        { SOLSTICE_DAY, 5.75 },
        { SOLSTICE_DAY, 12.0 },
        { SOLSTICE_DAY, 18.25 },
        { FULL_MOON_DAY, 0.25 },
    };
    sim_set_calendar(sim, TIMES[key].day, TIMES[key].hour * CLOCK_HOUR_S);
}
