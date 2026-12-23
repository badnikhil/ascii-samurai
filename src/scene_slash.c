/* scene slash: posts, rocks and stones on a bare patch of a meadow, for her blade to meet. */
#include <math.h>
#include <stdio.h>

#include "grass_sow.h"
#include "ground.h"
#include "scene_list.h"

#define START_X_M 56.0f
#define START_Y_M 52.0f
#define BARE_WEST_M 5.0f
#define BARE_EAST_M 14.0f
#define BARE_SOUTH_M 4.0f
#define BARE_NORTH_M 4.0f
#define START_HOUR 10.0
#define PLACE_ROCK_EAST_M 6.0f
#define PLACE_STONES_EAST_M 11.0f
#define PLACE_GRASS_NORTH_M 9.0f

#define THIN_POST_EAST_M 1.0f
#define THIN_POST_NORTH_M 0.0f
#define THIN_POST_RADIUS_M 0.08f
#define THIN_POST_HEIGHT_M 1.9f

#define ROW_COUNT 5
#define ROW_EAST_M 12.0f
#define ROW_SOUTH_M (-0.5f)
#define ROW_STEP_M 0.25f

#define TOSS_AHEAD_M 1.0f
#define TOSS_HEIGHT_M 1.0f
#define TOSS_UP_MPS 3.0f
#define THROW_AHEAD_M 5.0f
#define THROW_HEIGHT_M 1.2f
#define THROW_SPEED_MPS 9.0f
#define THROW_UP_MPS 2.3f

typedef enum { PROP_POST, PROP_BALL, PROP_WALL } PropKind;

typedef struct {
    PropKind kind;
    Vec2 offset_m; /* from the start: x east, y north (m) */
    Vec2 half_m;   /* wall half-size (m) */
    float radius_m, height_m;
    const SurfaceProps *surface;
} PropSpec;

static const PropSpec PROPS[] = {
    /* 16 cm across: a cut through it needs about 500 J */
    { PROP_POST, { THIN_POST_EAST_M, THIN_POST_NORTH_M }, { 0, 0 }, THIN_POST_RADIUS_M,
      THIN_POST_HEIGHT_M, &SURFACE_WOOD },
    { PROP_POST, { 0.0f, 2.2f }, { 0, 0 }, 0.15f, 2.2f, &SURFACE_WOOD },
    { PROP_BALL, { 7.15f, 0.0f }, { 0, 0 }, 0.45f, 0.0f, &SURFACE_STONE },
    { PROP_WALL, { 6.0f, 2.0f }, { 0.2f, 0.5f }, 0.0f, 1.5f, &SURFACE_STONE },
};

static void setup(Sim *sim);
static void clear_grass(Sim *sim, Vec2 min, Vec2 max);
static Shape prop_shape(const PropSpec *prop, Vec3 foot);
static void on_key(Sim *sim, int32_t key);
static void toss_before_her(Sim *sim);
static void throw_at_her(Sim *sim);
static void stone_on_post(Sim *sim);
static void lay_stone_row(Sim *sim);
static void stone_before_her(Sim *sim, float ahead_m, float height_m, float along_mps,
                             float up_mps);
static void add_stone(Sim *sim, Vec3 at, Vec3 vel_mps);

const SceneDef scene_slash = {
    .name = "slash",
    .summary = "posts, rocks and stones for her blade to meet",
    .setup = setup,
    .places = { { "start", { START_X_M, START_Y_M } },
                { "a rock", { START_X_M + PLACE_ROCK_EAST_M, START_Y_M } },
                { "stones on the ground", { START_X_M + PLACE_STONES_EAST_M, START_Y_M } },
                { "in the grass", { START_X_M, START_Y_M + PLACE_GRASS_NORTH_M } } },
    .on_key = on_key,
    .key_names = { "toss a stone up before her", "throw a stone at her", "a stone on a post",
                   "stones on the ground again" },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, START_HOUR * CLOCK_HOUR_S);
    grass_sow(&sim->grass, &sim->terrain);
    clear_grass(sim, (Vec2){ START_X_M - BARE_WEST_M, START_Y_M - BARE_SOUTH_M },
                (Vec2){ START_X_M + BARE_EAST_M, START_Y_M + BARE_NORTH_M });
    for (size_t i = 0; i < sizeof PROPS / sizeof PROPS[0]; i++) {
        Vec3 foot = { START_X_M + PROPS[i].offset_m.x, START_Y_M + PROPS[i].offset_m.y, 0 };
        foot.z = terrain_height(&sim->terrain, foot.x, foot.y);
        const Shape shape = prop_shape(&PROPS[i], foot);
        colliders_add_prop(&sim->colliders, &shape, PROPS[i].surface);
    }
    lay_stone_row(sim);
}

static void clear_grass(Sim *sim, Vec2 min, Vec2 max) {
    const GroundRect rect = ground_prepare_write(&sim->ground, ground_rect_covering(min, max));
    for (int32_t iy = rect.iy0; iy < rect.iy1; iy++) {
        for (int32_t ix = rect.ix0; ix < rect.ix1; ix++) {
            grass_make_bare(&sim->grass, ground_index(&sim->ground, ix, iy));
        }
    }
    grass_fields_changed(&sim->grass);
}

static Shape prop_shape(const PropSpec *prop, Vec3 foot) {
    switch (prop->kind) {
    case PROP_POST: return shape_post(foot, prop->radius_m, prop->height_m);
    case PROP_BALL:
        foot.z += prop->radius_m;
        return shape_ball(foot, prop->radius_m);
    case PROP_WALL: return shape_wall(foot, prop->half_m, prop->height_m);
    }
    return (Shape){ 0 };
}

static void on_key(Sim *sim, int32_t key) {
    void (*const actions[SCENE_KEYS])(Sim *) = { toss_before_her, throw_at_her, stone_on_post,
                                                 lay_stone_row };
    actions[key](sim);
}

static void toss_before_her(Sim *sim) {
    stone_before_her(sim, TOSS_AHEAD_M, TOSS_HEIGHT_M, 0, TOSS_UP_MPS);
}

static void throw_at_her(Sim *sim) {
    stone_before_her(sim, THROW_AHEAD_M, THROW_HEIGHT_M, -THROW_SPEED_MPS, THROW_UP_MPS);
}

static void stone_on_post(Sim *sim) {
    const float x = START_X_M + THIN_POST_EAST_M;
    const float y = START_Y_M + THIN_POST_NORTH_M;
    const float z = terrain_height(&sim->terrain, x, y) + THIN_POST_HEIGHT_M + STONE_RADIUS_M;
    add_stone(sim, (Vec3){ x, y, z }, (Vec3){ 0, 0, 0 });
}

static void lay_stone_row(Sim *sim) {
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        const float x = START_X_M + ROW_EAST_M;
        const float y = START_Y_M + ROW_SOUTH_M + ROW_STEP_M * (float)i;
        const Vec3 at = { x, y, terrain_height(&sim->terrain, x, y) + STONE_RADIUS_M };
        add_stone(sim, at, (Vec3){ 0, 0, 0 });
    }
}

static void stone_before_her(Sim *sim, float ahead_m, float height_m, float along_mps,
                             float up_mps) {
    const HeroMotion hero = sim_hero_motion(sim);
    const Vec2 ahead = { cosf(hero.facing_rad), sinf(hero.facing_rad) };
    const Vec3 at = { hero.pos.x + ahead_m * ahead.x, hero.pos.y + ahead_m * ahead.y,
                      hero.pos.z + height_m };
    const Vec3 vel = { along_mps * ahead.x, along_mps * ahead.y, up_mps };
    add_stone(sim, at, vel);
}

static void add_stone(Sim *sim, Vec3 at, Vec3 vel_mps) {
    if (!stones_add(&sim->stones, &sim->bodies, at, vel_mps)) {
        fprintf(stderr, "scene slash: no room for a stone\n");
    }
}
