/* scene pins: a row of posts and a low pen on level ground, and keys that send stones at them: for
 * the collisions of bodies with colliders and with each other. */
#include <math.h>
#include <stdio.h>

#include "scene_list.h"

#define START_X_M 48.0f
#define START_Y_M 64.0f
#define POST_COUNT 7
#define POST_RADIUS_M 0.12f
#define POST_HEIGHT_M 2.2f
#define POST_SPACING_M 1.0f
#define PEN_HALF_M 0.24f /* the low square of walls the stones rain into */
#define PEN_WALL_M 0.05f
#define PEN_HEIGHT_M 0.12f
#define RAIN_STONES 20
#define RAIN_PER_LAYER 4

/* from the start: x east, y north */
static const Vec2 POSTS_FROM = { 3, 0.5f }; /* a row that runs away to the north */
static const Vec2 PEN_AT = { -1.4f, 0.8f };
static const Vec2 HEAD_ON_AT = { 0.3f, 1.6f };

static void setup(Sim *sim);
static void add_prop(Sim *sim, Shape shape);
static void on_key(Sim *sim, int32_t key);
static void fan_at_the_posts(Sim *sim);
static void head_on(Sim *sim);
static void rain_into_the_pen(Sim *sim);
static void pyramid(Sim *sim);
static void add_stone(Sim *sim, Vec3 at, Vec3 vel_mps);

const SceneDef scene_pins = {
    .name = "pins",
    .summary = "posts and a pen that stones bounce off and pile up in",
    .setup = setup,
    .places = { { "start", { START_X_M, START_Y_M } },
                { "west of the posts", { 49.5f, 65.5f } },
                { "beside the pen", { 45.8f, 65 } } },
    .on_key = on_key,
    .key_names = { "stones at the posts", "two stones head-on", "stones into the pen",
                   "a pyramid of stones" },
};

static void setup(Sim *sim) {
    sim_set_calendar(sim, 172, 10 * CLOCK_HOUR_S);
    for (int32_t i = 0; i < POST_COUNT; i++) {
        Vec3 foot = { START_X_M + POSTS_FROM.x + (float)(i % 2) * 0.6f,
                      START_Y_M + POSTS_FROM.y + POST_SPACING_M * (float)i, 0 };
        add_prop(sim, shape_post(foot, POST_RADIUS_M, POST_HEIGHT_M));
    }
    const float x = START_X_M + PEN_AT.x, y = START_Y_M + PEN_AT.y, half_m = PEN_HALF_M;
    const Vec2 along_x = { half_m + PEN_WALL_M, PEN_WALL_M / 2 },
               along_y = { PEN_WALL_M / 2, half_m };
    add_prop(sim, shape_wall((Vec3){ x, y - half_m, 0 }, along_x, PEN_HEIGHT_M));
    add_prop(sim, shape_wall((Vec3){ x, y + half_m, 0 }, along_x, PEN_HEIGHT_M));
    add_prop(sim, shape_wall((Vec3){ x - half_m, y, 0 }, along_y, PEN_HEIGHT_M));
    add_prop(sim, shape_wall((Vec3){ x + half_m, y, 0 }, along_y, PEN_HEIGHT_M));
}

static void add_prop(Sim *sim, Shape shape) {
    colliders_add_prop(&sim->colliders, &shape, &SURFACE_WOOD);
}

static void on_key(Sim *sim, int32_t key) {
    void (*const actions[SCENE_KEYS])(Sim *) = { fan_at_the_posts, head_on, rain_into_the_pen,
                                                 pyramid };
    actions[key](sim);
}

/* side by side, at chest height and 9 m/s: each meets its post a little further off the middle */
static void fan_at_the_posts(Sim *sim) {
    for (int32_t i = 0; i < POST_COUNT; i++) {
        float off_m = 0.045f * (float)(i - POST_COUNT / 2);
        Vec3 from = { START_X_M + 0.8f,
                      START_Y_M + POSTS_FROM.y + POST_SPACING_M * (float)i + off_m, 1.2f };
        add_stone(sim, from, (Vec3){ 9, 0, 1 });
    }
}

static void head_on(Sim *sim) {
    Vec3 middle = { START_X_M + HEAD_ON_AT.x, START_Y_M + HEAD_ON_AT.y, 1.2f };
    add_stone(sim, (Vec3){ middle.x - 1.2f, middle.y, middle.z }, (Vec3){ 4, 0, 2.5f });
    add_stone(sim, (Vec3){ middle.x + 1.2f, middle.y, middle.z }, (Vec3){ -4, 0, 2.5f });
}

static void rain_into_the_pen(Sim *sim) {
    for (int32_t i = 0; i < RAIN_STONES; i++) {
        float east_m = 0.16f * (float)(i % 2) - 0.08f + 0.01f * (float)(i % 3);
        float north_m = 0.16f * (float)(i / 2 % 2) - 0.08f + 0.01f * (float)(i % 5);
        Vec3 at = { START_X_M + PEN_AT.x + east_m, START_Y_M + PEN_AT.y + north_m,
                    1 + 0.25f * (float)(i / RAIN_PER_LAYER) };
        add_stone(sim, at, (Vec3){ 0, 0, 0 });
    }
}

/* three layers: a triangle of six, one of three, and the top */
static void pyramid(Sim *sim) {
    const float r = STONE_RADIUS_M, row_m = r * sqrtf(3), layer_m = 2 * r * sqrtf(2.0f / 3);
    for (int32_t layer = 0; layer < 3; layer++) {
        int32_t side = 3 - layer;
        for (int32_t row = 0; row < side; row++) {
            for (int32_t i = 0; i < side - row; i++) {
                add_stone(sim,
                          (Vec3){ START_X_M + 1 + r * (float)(2 * i + row + layer),
                                  START_Y_M - 0.8f + row_m * ((float)row + (float)layer / 3),
                                  r + layer_m * (float)layer },
                          (Vec3){ 0, 0, 0 });
            }
        }
    }
}

static void add_stone(Sim *sim, Vec3 at, Vec3 vel_mps) {
    if (!stones_add(&sim->stones, &sim->bodies, at, vel_mps)) {
        fprintf(stderr, "scene pins: no room for a stone\n");
    }
}
