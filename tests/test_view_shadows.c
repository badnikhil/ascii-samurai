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
#define HAKAMA_RODS 24
#define CLOTHES_RODS (HAKAMA_RODS + 18) /* tail, ribbons, sleeves, ends of the sash */
#define ANOTHER_STEP 40                 /* to look at a pose now and then */

typedef struct {
    Scene scene;
    ViewOut out;
} Standing;

static bool standing_setup(Standing *fixture);
static void standing_teardown(Standing *fixture);
static const Shadows *cast_at(Standing *fixture, int32_t day, float hour);
static int32_t shapes_in(const Shadows *shadows);
static int32_t parts_of_her(void);
static float outside_m(const ShadowCaster *rods, int32_t count, Vec3 at);

FIXTURE(Standing, standing_setup, standing_teardown)

TEST_F(Standing, her_body_casts_from_the_soles_to_the_crown) {
    const Shadows *shadows = cast_at(fixture, SOLSTICE_DAY, 9);
    const float ground_m = shadows->focus.z;
    CHECK_INT(shadows->hero_count, parts_of_her() + CLOTHES_RODS + SHEATHED_RODS);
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
    CHECK_INT(shadows->hero_count, parts_of_her() + CLOTHES_RODS + count);
    const ShadowCaster *point = &shadows->casters[shadows->hero_count - 1];
    CHECK_NEAR(point->b[0], rods[count - 1].b.x, 1e-6f);
    CHECK_NEAR(point->b[2], rods[count - 1].b.z, 1e-6f);
}

/* Running, cutting and jumping: from the middle of each of its rows nearly to the cloth there is
 * something in the light's way, and nothing far outside the cloth. The legs are not asked. */
TEST_F(Standing, hakama_casts_as_a_filled_shape_as_wide_as_the_cloth) {
    const HeroCloth *outfit = &fixture->scene.sim.outfit;
    const ClothPiece *piece = &outfit->cloth.pieces[OUTFIT_HAKAMA];
    Input in = input_neutral();
    for (int32_t i = 0; i < 10 * ANOTHER_STEP; i++) {
        in.held[ACT_RUN] = true;
        in.move = (Vec2){ i < 5 * ANOTHER_STEP, i > 3 * ANOTHER_STEP && i < 5 * ANOTHER_STEP };
        in.pressed[ACT_ATTACK] = i == 6 * ANOTHER_STEP;
        in.pressed[ACT_JUMP] = i == 8 * ANOTHER_STEP;
        scene_step(&fixture->scene, &in);
        if (i % ANOTHER_STEP) {
            continue;
        }
        const Shadows *shadows = cast_at(fixture, SOLSTICE_DAY, 9);
        const ShadowCaster *rods = &shadows->casters[parts_of_her() + CLOTHES_RODS - HAKAMA_RODS];
        for (int32_t row = 0; row < piece->rows; row++) {
            const Vec3 *cloth = &outfit->cloth.pos[piece->first + row * piece->cols];
            Vec3 middle = { 0, 0, 0 };
            float widest_m = 0;
            for (int32_t col = 0; col < piece->cols; col++) {
                middle = vec3_add(middle, vec3_scale(cloth[col], 1 / (float)piece->cols));
            }
            for (int32_t col = 0; col < piece->cols; col++) {
                for (float out = 0; out < 0.8f; out += 0.1f) {
                    Vec3 at = vec3_add(outfit->origin, vec3_lerp(middle, cloth[col], out));
                    at.z += row + 1 == piece->rows ? 0.03f : 0; /* the hem is rounded off */
                    /* one pleat that sticks out alone may be missed */
                    CHECK(outside_m(rods, HAKAMA_RODS, at) < 0.06f);
                }
                widest_m = fmaxf(widest_m, vec3_len(vec3_sub(cloth[col], middle)));
            }
            for (int32_t k = (row - 1) * HAKAMA_RODS / (piece->rows - 1);
                 row > 0 && k < row * HAKAMA_RODS / (piece->rows - 1); k++) {
                const Vec3 end = { rods[k].b[0], rods[k].b[1], rods[k].b[2] };
                const Vec3 off = vec3_sub(end, vec3_add(outfit->origin, middle));
                CHECK(hypotf(off.x, off.y) + rods[k].b[3] < widest_m + 0.01f);
            }
        }
    }
}

/* a rod for each oval: as long as it is, along its longest side */
TEST_F(Standing, ovals_of_her_body_cast_as_long_and_as_thick_as_they_are) {
    const Shadows *shadows = cast_at(fixture, SOLSTICE_DAY, 9);
    const BodyPose pose = body_pose_at(&fixture->scene.sim.gait.body, 1);
    int32_t at = 0;
    for (int32_t i = 0; i < BODY_ROD_COUNT; i++) {
        at += body_sides(BODY_RODS[i].twice);
    }
    for (int32_t i = 0; i < BODY_OVAL_COUNT; i++) {
        const Vec3 half = BODY_OVALS[i].half;
        const BodyAxes *axes = &pose.axes[BODY_OVALS[i].middle.turn];
        const float longest_m = fmaxf(half.x, fmaxf(half.y, half.z));
        const Vec3 axis = longest_m == half.y   ? axes->left
                          : longest_m == half.z ? axes->up
                                                : axes->fwd;
        for (int32_t side = 0; side < body_sides(BODY_OVALS[i].twice); side++, at++) {
            const ShadowCaster *rod = &shadows->casters[at];
            const Vec3 along = { rod->b[0] - rod->a[0], rod->b[1] - rod->a[1],
                                 rod->b[2] - rod->a[2] };
            CHECK_NEAR(rod->a[3], (half.x + half.y + half.z - longest_m) / 2, 1e-5f);
            CHECK_NEAR(fabsf(vec3_dot(along, axis)) / 2 + rod->a[3], longest_m, 1e-3f);
            CHECK_NEAR(vec3_len(along) / 2 + rod->a[3], longest_m, 1e-3f);
        }
    }
}

/* between two steps she casts from where she is drawn, not from where she was */
TEST_F(Standing, shadow_of_a_runner_keeps_its_place_at_her_feet_between_two_steps) {
    Input in = input_neutral();
    in.held[ACT_RUN] = true;
    in.move = (Vec2){ 1, 0 };
    for (int32_t i = 0; i < SIM_HZ; i++) {
        scene_step(&fixture->scene, &in);
    }
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 9 * CLOCK_HOUR_S);
    float ahead_m[2], hers_m[2];
    for (int32_t i = 0; i < 2; i++) {
        scene_draw(&fixture->scene, (float)i, &fixture->out);
        const Shadows *shadows = &fixture->out.shadows;
        hers_m[i] = shadows->focus.x;
        ahead_m[i] = shadows->hero_middle.x - shadows->focus.x;
    }
    CHECK(hers_m[1] - hers_m[0] > 0.05f);
    CHECK_NEAR(ahead_m[1], ahead_m[0], 0.02f);
}

/* until the sun is down, though hardly anything of it is left then */
TEST_F(Standing, shadows_last_until_the_sun_touches_the_horizon) {
    CHECK(cast_at(fixture, SOLSTICE_DAY, 19.14f)->on);
    CHECK(sim_sky(&fixture->scene.sim)->sun_dir.z < 0.01f);
    CHECK(!cast_at(fixture, SOLSTICE_DAY, 19.25f)->on);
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

/* she at 1 km from the focus, then posts at 1, 2, 3 ... m in an order that is not theirs, balls
 * among them */
/* A post of 3 m on a hill of 8 m, seen from the plain: measured from its own foot its shadow would
 * end before the picture begins. */
TEST(thing_on_a_hill_outside_the_picture_counts_down_on_the_plain) {
    static Scene scene;
    ViewOut out = { 0 };
    const SceneConfig config = {
        scene_find("shadows"), { .seed = SEED }, VIEW_TOPDOWN, CELLS_PER_METRE
    };
    if (CHECK(scene_init(&scene, &config)) && CHECK(view_out_init(&out, COLS, ROWS))) {
        sim_place_hero(&scene.sim, (Vec2){ 74, 55.6f });
        scene_start_at(&scene, SOLSTICE_DAY, 17.5 * CLOCK_HOUR_S);
        scene_draw(&scene, 1, &out);
        const int32_t without = shapes_in(&out.shadows);
        const Shape post =
            shape_post((Vec3){ 44, 64, terrain_height(&scene.sim.terrain, 44, 64) }, 0.1f, 3);
        colliders_add(&scene.sim.colliders, &post, &SURFACE_WOOD);
        scene_draw(&scene, 1, &out);
        CHECK_INT(shapes_in(&out.shadows), without + 1);
    }
    view_out_free(&out);
    scene_shutdown(&scene);
}

TEST(shape_with_round_ends_casts_from_its_lower_end_to_its_upper_one) {
    static Shadows shadows;
    shadows.count = 0;
    const Shape capsule = {
        .at = { 3, 4 }, .radius_m = 0.3f, .z0 = 1, .z1 = 2, .round_ends = true
    };
    shadow_add_shape(&shadows, &capsule);
    CHECK_NEAR(shadows.casters[0].a[2], 1, 0);
    CHECK_NEAR(shadows.casters[0].b[2], 2, 0);
    CHECK_NEAR(shadows.casters[0].b[3], 0.3f, 0);
}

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

/* how far a place lies from the nearest of the rods; 0 or less: in one */
static float outside_m(const ShadowCaster *rods, int32_t count, Vec3 at) {
    float least_m = INFINITY;
    for (int32_t i = 0; i < count; i++) {
        const Vec3 a = { rods[i].a[0], rods[i].a[1], rods[i].a[2] };
        const Vec3 b = { rods[i].b[0], rods[i].b[1], rods[i].b[2] };
        const Vec3 way = vec3_sub(b, a);
        const float part =
            clampf(vec3_dot(vec3_sub(at, a), way) / fmaxf(vec3_dot(way, way), 1e-9f), 0, 1);
        least_m = fminf(least_m, vec3_len(vec3_sub(at, vec3_lerp(a, b, part))) -
                                     lerpf(rods[i].a[3], rods[i].b[3], part));
    }
    return least_m;
}
