/* scene slash: posts, rocks and stones on a bare patch of a meadow, for her blade to meet. */
#include <math.h>
#include <stdio.h>

#include "grass_sow.h"
#include "scene_list.h"

#define START_X_M 56.0f
#define START_Y_M 52.0f
#define BARE_WEST_M 5.0f
#define BARE_EAST_M 14.0f
#define BARE_SOUTH_M 4.0f
#define BARE_NORTH_M 4.0f
#define START_HOUR 10.0
#define ROCK_M 0.45f
#define PLACE_ROCK_EAST_M 6.0f
#define PLACE_WALL_EAST_M 11.0f
#define PLACE_GRASS_NORTH_M 9.0f

/* The stones lie as high as her falling cut comes by, a step ahead of the place. */
#define WALL_EAST_M (PLACE_WALL_EAST_M + 0.95f)
#define WALL_HEIGHT_M 1.17f
#define ROW_COUNT 5
#define ROW_SOUTH_M (-0.4f)
#define ROW_STEP_M 0.2f

/* it hangs still for a moment where that cut comes, 0.44 s later */
#define TOSS_AHEAD_M 1.05f
#define TOSS_HEIGHT_M 0.3f
#define TOSS_UP_MPS 4.3f
#define THROW_AHEAD_M 5.0f
#define THROW_HEIGHT_M 1.2f
#define THROW_SPEED_MPS 9.0f
#define THROW_UP_MPS 2.3f

static void setup(Sim *sim);
static Vec3 ground_at(const Sim *sim, float east_m, float north_m);
static void on_key(Sim *sim, int32_t key);
static void toss_before_her(Sim *sim);
static void throw_at_her(Sim *sim);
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
                { "stones on a wall", { START_X_M + PLACE_WALL_EAST_M, START_Y_M } },
                { "in the grass", { START_X_M, START_Y_M + PLACE_GRASS_NORTH_M } } },
    .on_key = on_key,
    .key_names = { "toss a stone up before her", "throw a stone at her",
                   "stones on the wall again" },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, CLOCK_START_DAY_OF_YEAR, START_HOUR * CLOCK_HOUR_S);
    grass_sow(&sim->grass, &sim->terrain);
    grass_clear(&sim->grass, (Vec2){ START_X_M - BARE_WEST_M, START_Y_M - BARE_SOUTH_M },
                (Vec2){ START_X_M + BARE_EAST_M, START_Y_M + BARE_NORTH_M });
    Colliders *solid = &sim->colliders;
    /* 16 cm across: a cut through it needs 500 J, five times what she has */
    const Shape post = shape_post(ground_at(sim, 1.0f, 0), 0.08f, 1.9f);
    const Shape thick_post = shape_post(ground_at(sim, 0, 2.2f), 0.15f, 2.2f);
    const Shape block = shape_wall(ground_at(sim, 7.15f, 0), (Vec2){ 0.2f, 0.5f }, 1.5f);
    const Vec3 under_rock = ground_at(sim, 6.0f, 2.0f);
    const Shape rock =
        shape_ball((Vec3){ under_rock.x, under_rock.y, under_rock.z + ROCK_M }, ROCK_M);
    const Shape wall =
        shape_wall(ground_at(sim, WALL_EAST_M, 0), (Vec2){ 0.1f, 0.6f }, WALL_HEIGHT_M);
    colliders_add_prop(solid, &post, &SURFACE_WOOD);
    colliders_add_prop(solid, &thick_post, &SURFACE_WOOD);
    colliders_add_prop(solid, &block, &SURFACE_STONE);
    colliders_add_prop(solid, &rock, &SURFACE_STONE);
    colliders_add_prop(solid, &wall, &SURFACE_STONE);
    lay_stone_row(sim);
}

/* from the start */
static Vec3 ground_at(const Sim *sim, float east_m, float north_m) {
    const float x = START_X_M + east_m, y = START_Y_M + north_m;
    return (Vec3){ x, y, terrain_height(&sim->terrain, x, y) };
}

static void on_key(Sim *sim, int32_t key) {
    void (*const actions[SCENE_KEYS])(Sim *) = { toss_before_her, throw_at_her, lay_stone_row };
    if (actions[key]) {
        actions[key](sim);
    }
}

static void toss_before_her(Sim *sim) {
    stone_before_her(sim, TOSS_AHEAD_M, TOSS_HEIGHT_M, 0, TOSS_UP_MPS);
}

static void throw_at_her(Sim *sim) {
    stone_before_her(sim, THROW_AHEAD_M, THROW_HEIGHT_M, -THROW_SPEED_MPS, THROW_UP_MPS);
}

static void lay_stone_row(Sim *sim) {
    for (int32_t i = 0; i < ROW_COUNT; i++) {
        Vec3 at = ground_at(sim, WALL_EAST_M, ROW_SOUTH_M + ROW_STEP_M * (float)i);
        at.z += WALL_HEIGHT_M + STONE_RADIUS_M;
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
