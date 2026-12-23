/* What is collected to cast a shadow: her whole body first, then the things whose shadow can reach
 * the picture. How the shadows look is in gl_shadow.c. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "hero_body.h"
#include "hero_sword_draw.h"
#include "scene.h"
#include "view_shadows.h"

#define SEED 7
#define SOLSTICE_DAY 172
#define NEW_MOON_DAY 172
#define CELLS_PER_METRE 16
#define COLS 320
#define ROWS 90
#define SHEATHED_RODS 3 /* sheath, hilt, guard */

typedef struct {
    Scene scene;
    ViewOut out;
} Standing;

static bool standing_setup(Standing *fixture);
static void standing_teardown(Standing *fixture);
static const Shadows *cast_at(Standing *fixture, int32_t day, float hour);
static int32_t shapes_in(const Shadows *shadows);
static int32_t parts_of_her(void);

FIXTURE(Standing, standing_setup, standing_teardown)

TEST_F(Standing, her_body_casts_from_the_soles_to_the_crown) {
    const Shadows *shadows = cast_at(fixture, SOLSTICE_DAY, 9);
    const float ground_m = shadows->focus.z;
    CHECK_INT(shadows->hero_count, parts_of_her() + SHEATHED_RODS);
    CHECK_INT(shadows->hero_count, shadows->count); /* scene flat has nothing else */
    float lowest_m = INFINITY, highest_m = -INFINITY;
    for (int32_t i = 0; i < shadows->hero_count; i++) {
        const float *ends[] = { shadows->casters[i].a, shadows->casters[i].b };
        for (int32_t k = 0; k < 2; k++) {
            const Vec3 at = { ends[k][0], ends[k][1], ends[k][2] };
            const float r = ends[k][3];
            CHECK(r > 0 && r < 0.25f);
            lowest_m = fminf(lowest_m, at.z - r - ground_m);
            highest_m = fmaxf(highest_m, at.z + r - ground_m);
            CHECK(vec3_len(vec3_sub(at, shadows->hero_middle)) + r <=
                  shadows->hero_radius_m + 1e-4f);
        }
    }
    CHECK_NEAR(lowest_m, 0, 0.03f);
    CHECK_NEAR(highest_m, 1.7f, 0.15f);
}

TEST_F(Standing, sun_by_day_moon_by_night_and_nothing_without_either) {
    const Sim *sim = &fixture->scene.sim;
    const Shadows *shadows = cast_at(fixture, SOLSTICE_DAY, 9);
    CHECK(shadows->on);
    CHECK_NEAR(vec3_dot(shadows->to_light, sim_sky(sim)->sun_dir), 1, 1e-4f);
    shadows = cast_at(fixture, 187, 0);
    CHECK(shadows->on);
    CHECK_NEAR(vec3_dot(shadows->to_light, sim_sky(sim)->moon_dir), 1, 1e-4f);
    CHECK(!cast_at(fixture, NEW_MOON_DAY, 0)->on);
}

/* the drawn blade: as long a shadow as she and it are, seen in the pieces it is drawn with */
TEST_F(Standing, drawn_sword_casts_with_her) {
    const int32_t sheathed = cast_at(fixture, SOLSTICE_DAY, 9)->hero_count;
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = in.held[ACT_ATTACK] = true;
    scene_step(&fixture->scene, &in);
    in = input_neutral();
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        scene_step(&fixture->scene, &in);
    }
    scene_draw(&fixture->scene, 1, &fixture->out);
    const Shadows *shadows = &fixture->out.shadows;
    CHECK(shadows->hero_count > sheathed);
    SwordRod rods[SWORD_RODS];
    const int32_t count = hero_sword_rods(&fixture->scene.sim.sword, 1, rods);
    CHECK_INT(shadows->hero_count, parts_of_her() + count);
    const ShadowCaster *point = &shadows->casters[shadows->hero_count - 1];
    CHECK_NEAR(point->b[0], rods[count - 1].b.x, 1e-6f);
    CHECK_NEAR(point->b[2], rods[count - 1].b.z, 1e-6f);
}

/* 12 m east of her, outside the picture: only a low sun behind it brings its shadow in */
TEST_F(Standing, thing_outside_the_picture_counts_when_its_shadow_reaches_in) {
    const Vec3 feet = fixture->scene.sim.world.ents[fixture->scene.marker].pos;
    const Shape post = shape_post((Vec3){ feet.x + 12, feet.y, feet.z }, 0.1f, 3);
    Colliders *colliders = &fixture->scene.sim.colliders;
    const ColliderId id = colliders_add(colliders, &post, &SURFACE_WOOD);
    CHECK_INT(shapes_in(cast_at(fixture, SOLSTICE_DAY, 6)), 1);
    CHECK_INT(shapes_in(cast_at(fixture, SOLSTICE_DAY, 12)), 0);
    CHECK_INT(shapes_in(cast_at(fixture, SOLSTICE_DAY, 18)), 0);
    colliders_remove(colliders, id);
    CHECK_INT(shapes_in(cast_at(fixture, SOLSTICE_DAY, 6)), 0);
}

/* she at 10 m from the focus, then posts at 1, 2, 3 ... m in an order that is not theirs, balls
 * among them */
TEST(casters_beyond_the_room_there_is_are_those_farthest_away_and_never_hers) {
    enum { POSTS = SHADOW_CASTERS_MAX + 40, STRIDE = 7 }; /* 7 does not divide 296 */
    static Shadows shadows;
    memset(&shadows, 0, sizeof shadows);
    shadows.focus = (Vec3){ 100, 50, 0 };
    shadow_add_rod(&shadows, (Vec3){ 100, 1050, 0 }, 1, (Vec3){ 100, 1050, 1 }, 1);
    shadow_end_hero(&shadows);
    for (int32_t i = 0; i < POSTS; i++) {
        const float away_m = (float)(i * STRIDE % POSTS + 1);
        const Vec3 at = { 100 - away_m, 50, 0 };
        const Shape shape = i % 2 ? shape_post(at, 0.1f, 2) : shape_ball(at, 0.1f);
        shadow_add_shape(&shadows, &shape);
    }
    CHECK_INT(shadows.count, SHADOW_CASTERS_MAX);
    CHECK_NEAR(shadows.casters[0].a[1], 1050, 0);
    for (int32_t i = 1; i < shadows.count; i++) {
        CHECK(100 - shadows.casters[i].a[0] <= SHADOW_CASTERS_MAX - 1);
    }
}

static bool standing_setup(Standing *fixture) {
    const SceneConfig config = {
        scene_find("flat"), { .seed = SEED }, VIEW_TOPDOWN, CELLS_PER_METRE
    };
    return scene_init(&fixture->scene, &config) && view_out_init(&fixture->out, COLS, ROWS);
}

static void standing_teardown(Standing *fixture) {
    view_out_free(&fixture->out);
    scene_shutdown(&fixture->scene);
}

static const Shadows *cast_at(Standing *fixture, int32_t day, float hour) {
    scene_start_at(&fixture->scene, day, (double)hour * CLOCK_HOUR_S);
    scene_draw(&fixture->scene, 1, &fixture->out);
    return &fixture->out.shadows;
}

static int32_t shapes_in(const Shadows *shadows) {
    return shadows->on ? shadows->count - shadows->hero_count : -1;
}

/* the whole table of her body, both sides */
static int32_t parts_of_her(void) {
    int32_t parts = 0;
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        parts += body_sides(BODY_RODS[i].twice);
    }
    for (int32_t i = 0; i < BODY_OVAL_COUNT; i++) {
        parts += body_sides(BODY_OVALS[i].twice);
    }
    for (int32_t i = 0; i < BODY_STACK_COUNT; i++) {
        parts += BODY_STACKS[i].count;
    }
    return parts;
}
