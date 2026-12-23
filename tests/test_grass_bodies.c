#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "grass_bodies.h"
#include "grass_contact.h"
#include "grass_fixture.h"
#include "grass_trail.h"
#include "rng.h"

#define SEED 21
#define PI 3.14159265358979
#define DEG (180 / PI)
#define WORLD_POSTS 96
#define LEG_RADIUS_M 0.15f
#define PERSON_M 1.65f
#define STONE_RADIUS_M 0.05f
#define STONE_KG 1.4f

/* neither starts at the world's corner; the active rect reaches over the lawn on every side and
 * leaves the north of the field asleep */
static const GroundRect LAWN = { 128, 96, 192, 144 };
static const GroundRect FIELD = { 32, 16, 320, 368 };
static const Vec2 FOCUS = { 40.0f, 30.0f };
static const GroundCell PROBE = { 163, 121 }; /* its middle is (40.875, 30.375) */
static const GroundCell SLEEPER = { 163, 330 };

typedef struct {
    Terrain terrain;
    SimClock clock;
    GroundGrid grid;
    Grass grass;
} Lawn;

typedef Lawn Field;

typedef struct { /* a body that moves evenly */
    Vec2 from, vel_mps;
    float radius_m, height_m;
} Walk;

static bool lawn_setup(Lawn *fixture);
static bool field_setup(Field *fixture);
static void lawn_teardown(Lawn *fixture);
static bool start(Lawn *lawn, GroundRect extent);
static BodyProxy post_at(Vec2 at, Vec2 vel_mps);
static BodyProxy ball_at(Vec2 at, float up_m);
static void step_with(Lawn *lawn, const BodyProxy *body, Vec2 held_at);
static void walk(Lawn *lawn, Walk how, float for_s);
static void tread(Lawn *lawn, GrassTread how);
static GrassTread foot_at(Vec2 at, float pressure_pa);
static Vec2 beside(Vec2 lean, float length_m, const GrassObstacle *o);
static double deepest_inside(Vec2 lean, float length_m, const GrassBeside *it);
static double lying(const Lawn *lawn, GroundCell cell);
static double wear(const Lawn *lawn, GroundCell cell);
static double lean_at(const Lawn *lawn, GroundCell cell);
static double energy(const Lawn *lawn, GroundCell cell, Vec2 held_at);
static uint32_t hash_outside(const Lawn *lawn, GroundRect box);

FIXTURE(Lawn, lawn_setup, lawn_teardown)
FIXTURE(Field, field_setup, lawn_teardown)

/* the way out beside a ball or a post, against points along the rod */

TEST(no_rod_is_left_inside_a_ball_or_a_post) {
    Rng rng;
    rng_seed(&rng, 5);
    double deepest = 0;
    int32_t moved = 0;
    for (int32_t i = 0; i < 40000; i++) {
        GrassObstacle o = { .radius_m = rng_range(&rng, 0.03f, 0.4f), .is_post = i % 2 == 0 };
        o.centre_up_m = o.radius_m + (i % 3 == 0 ? rng_range(&rng, 0, 0.4f) : 0);
        const float length = rng_range(&rng, 0.05f, 1), away = rng_range(&rng, 0, TAU_F);
        const float distance = rng_range(&rng, 0, o.radius_m + length);
        o.at_m = (Vec2){ distance * cosf(away), distance * sinf(away) };
        const float over = rng_range(&rng, 0, GRASS_MAX_LEAN_RAD), way = rng_range(&rng, 0, TAU_F);
        const Vec2 lean = { over * cosf(way), over * sinf(way) };
        const Vec2 out = beside(lean, length, &o);
        CHECK(vec2_len(out) <= GRASS_MAX_LEAN_RAD + 1e-5f);
        moved += out.x != lean.x || out.y != lean.y;
        if (vec2_len(out) < GRASS_MAX_LEAN_RAD - 1e-4f) { /* else it is pressed to the ground */
            const GrassBeside it = { o.at_m, o.centre_up_m, o.radius_m, o.is_post };
            deepest = fmax(deepest, deepest_inside(out, length, &it));
        }
    }
    printf("    %d of 40000 rods moved, the deepest left %.2f mm inside\n", moved, deepest * 1e3);
    CHECK(moved > 5000);
    CHECK(deepest < 1e-3);
}

TEST(rod_that_clears_the_thing_is_left_alone) {
    const GrassObstacle post = {
        .at_m = { 0.5f, 0 }, .centre_up_m = 0.15f, .radius_m = 0.15f, .is_post = true
    };
    const Vec2 nearly = { 0.4f, 0 }; /* 0.8 sin 0.4 = 0.31 of 0.35 m */
    const Vec2 out = beside(nearly, 0.8f, &post);
    CHECK_NEAR(out.x, nearly.x, 0);
    const Vec2 past_it = { 0, 1.2f };
    CHECK_NEAR(beside(past_it, 0.8f, &post).y, 1.2, 1e-7);
}

/* A post 0.5 m to the east with its near side at 0.35 m: the tip of 0.8 m reaches it at
 * asin(0.35 / 0.8). A ball that lies on the ground is touched by the tangent from the foot,
 * 2 atan(r / d) over the ground. */
TEST(rod_that_leans_into_a_thing_is_put_against_it) {
    const Vec2 into = { 0.9f, 0 };
    const GrassObstacle post = {
        .at_m = { 0.5f, 0 }, .centre_up_m = 0.15f, .radius_m = 0.15f, .is_post = true
    };
    CHECK_NEAR(beside(into, 0.8f, &post).x, asin(0.35 / 0.8), 1e-5);
    const GrassObstacle ball = { .at_m = { 0.3f, 0 }, .centre_up_m = 0.2f, .radius_m = 0.2f };
    const double tangent = PI / 2 - 2 * atan(0.2 / 0.3);
    CHECK_NEAR(beside(into, 0.8f, &ball).x, tangent, 1e-5);
    const GrassObstacle above = { .at_m = { 0.1f, 0 }, .centre_up_m = 0.2f, .radius_m = 0.2f };
    CHECK_NEAR(beside((Vec2){ 0, 0 }, 0.8f, &above).x, PI / 2 - 2 * atan(0.2 / 0.1),
               1e-5); /* below 0: to the west */
}

/* a ball that hangs 10 cm over the ground holds down what is under it, and no further than that */
TEST(rod_under_a_thing_rises_as_far_as_the_thing_lets_it) {
    const GrassObstacle ball = { .at_m = { 0.4f, 0 }, .centre_up_m = 0.3f, .radius_m = 0.2f };
    const Vec2 out = beside((Vec2){ 1.15f, 0 }, 0.8f, &ball);
    CHECK_NEAR(out.x, PI / 2 - (atan(0.3 / 0.4) - asin(0.2 / 0.5)), 1e-5);
}

/* tufts */

TEST_F(Lawn, tufts_beside_a_person_who_stands_lean_away_from_her) {
    const Vec2 at = ground_cell_centre(PROBE);
    const BodyProxy person = post_at(at, (Vec2){ 0, 0 });
    for (int32_t i = 0; i < 600; i++) {
        step_with(fixture, &person, (Vec2){ 0.6f, 0 });
    }
    /* the wind holds all grass to the east at 0.6 rad; the tuft a cell to the west would lean
     * 0.5 sin 0.6 = 0.28 m, but she begins 0.10 m from it */
    const GroundCell west = { PROBE.ix - 1, PROBE.iy }, east = { PROBE.ix + 1, PROBE.iy };
    CHECK_NEAR(lean_at(fixture, west), asin(0.10 / 0.5), 1e-3);
    CHECK_NEAR(lean_at(fixture, east), 0.6, 1e-3);
    CHECK_NEAR(vec2_len(grass_sway_at(&fixture->grass, west).rate_rad_s), 0, 1e-2);
}

TEST_F(Lawn, no_tuft_passes_through_a_body_at_any_speed) {
    static const float SPEEDS[] = { 0.5f, 1.35f, 4.5f, 6.5f };
    for (int32_t i = 0; i < 4; i++) {
        const Vec2 vel = { SPEEDS[i] * 0.8f, SPEEDS[i] * 0.6f };
        Vec2 at = { 36, 27 };
        double deepest = 0;
        for (int32_t n = 0; at.x < 44; n++) {
            const BodyProxy person = post_at(at, vel);
            step_with(fixture, &person, (Vec2){ 0.4f, -0.2f });
            const GroundRect near = ground_rect_covering((Vec2){ at.x - 0.7f, at.y - 0.7f },
                                                         (Vec2){ at.x + 0.7f, at.y + 0.7f });
            for (int32_t c = 0; c < 36; c++) {
                const GroundCell cell = { near.ix0 + c % 6, near.iy0 + c / 6 };
                const Vec2 lean = grass_sway_at(&fixture->grass, cell).lean_rad;
                const Vec2 to = vec2_sub(at, ground_cell_centre(cell));
                const GrassBeside it = { to, LEG_RADIUS_M, LEG_RADIUS_M, true };
                if (vec2_len(lean) < GRASS_MAX_LEAN_RAD - 1e-3f) {
                    deepest = fmax(deepest, deepest_inside(lean, 0.5f, &it));
                }
            }
            at = vec2_add(at, vec2_scale(vel, SIM_DT_S));
        }
        CHECK(deepest < 1e-3);
    }
}

/* she passes the probe 0.1 m to its south */
TEST_F(Lawn, grass_closes_behind_her_with_one_small_overshoot) {
    walk(fixture, (Walk){ { 38.875f, 30.275f }, { 1.35f, 0 }, LEG_RADIUS_M, PERSON_M }, 0);
    float furthest = 0, back = 0;
    const Vec2 vel = { 1.35f, 0 };
    for (int32_t i = 0; i < 5 * SIM_HZ; i++) {
        const BodyProxy person =
            post_at((Vec2){ 38.875f + vel.x * (float)i / SIM_HZ, 30.275f }, vel);
        step_with(fixture, &person, (Vec2){ 0, 0 });
        const Vec2 lean = grass_sway_at(&fixture->grass, PROBE).lean_rad;
        furthest = fmaxf(furthest, lean.y);
        back = fminf(back, lean.y);
    }
    printf("    pushed %.1f degrees aside, %.1f back past upright\n", (double)furthest * DEG,
           (double)-back * DEG);
    CHECK(furthest > 0.1f);
    CHECK(-back > 0.1f * furthest && -back < 0.38f * furthest);
}

TEST_F(Lawn, grass_stands_again_three_seconds_after_she_has_passed) {
    walk(fixture, (Walk){ { 36, 30.2f }, { 1, 0 }, LEG_RADIUS_M, PERSON_M }, 8);
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        step_with(fixture, NULL, (Vec2){ 0, 0 });
    }
    double furthest = 0;
    for (int32_t i = 0; i < 64 * 48; i++) {
        furthest =
            fmax(furthest, lean_at(fixture, (GroundCell){ LAWN.ix0 + i % 64, LAWN.iy0 + i / 64 }));
    }
    CHECK(furthest < 0.05);
}

/* a stone of 5 cm between the middles of two cells, or anywhere else */
TEST_F(Lawn, rolling_stone_sways_the_grass_on_every_line_at_every_speed) {
    static const float SPEEDS[] = { 2, 5, 10 };
    double least = 100;
    for (int32_t line = 0; line < 10; line++) {
        for (int32_t k = 0; k < 3; k++) {
            grass_pluck(&fixture->grass, (Vec2){ 0, 0 });
            BodyProxy stone = ball_at((Vec2){ 39, 30.25f + 0.025f * (float)line }, 0);
            stone.vel_mps.x = SPEEDS[k];
            double fastest = 0, furthest = 0;
            for (; stone.foot.x < 42; stone.foot.x += SPEEDS[k] * SIM_DT_S) {
                step_with(fixture, &stone, (Vec2){ 0, 0 });
                for (int32_t row = 0; row < 3; row++) {
                    const GroundCell cell = { PROBE.ix, PROBE.iy - 1 + row };
                    const GrassSway sway = grass_sway_at(&fixture->grass, cell);
                    fastest = fmax(fastest, (double)vec2_len(sway.rate_rad_s));
                    furthest = fmax(furthest, (double)vec2_len(sway.lean_rad));
                }
            }
            least = fmin(least, furthest);
            CHECK(fastest < 15);
        }
    }
    printf("    on the line where it is touched least a tuft leans %.0f degrees\n", least * DEG);
    CHECK(least > 5 / DEG);
}

/* the drag of the air is quadratic: what a swing loses grows with its width */
TEST_F(Lawn, wide_swing_overshoots_less_than_a_narrow_one) {
    static const double WIDTHS[] = { 0.2, 1.4 };
    double overshoot[2];
    for (int32_t i = 0; i < 2; i++) {
        grass_pluck(&fixture->grass, (Vec2){ (float)WIDTHS[i], 0 });
        float back = 0;
        for (int32_t n = 0; n < 90; n++) {
            step_with(fixture, NULL, (Vec2){ 0, 0 });
            back = fminf(back, grass_sway_at(&fixture->grass, PROBE).lean_rad.x);
        }
        overshoot[i] = (double)-back / WIDTHS[i];
    }
    CHECK_NEAR(overshoot[0], exp(-PI * 0.3 / sqrt(1 - 0.09)), 0.01);
    CHECK(overshoot[1] < 0.8 * overshoot[0]);
}

/* swing and pull of the tuft towards where it is held, per unit of its inertia */
TEST_F(Lawn, body_at_rest_gives_grass_no_energy) {
    const Vec2 held = { -0.5f, 0.2f };
    const BodyProxy person = post_at((Vec2){ 40.75f, 30.45f }, (Vec2){ 0, 0 });
    grass_pluck(&fixture->grass, (Vec2){ 1.2f, -0.4f });
    for (int32_t i = 0; i < 2; i++) {
        step_with(fixture, &person, held); /* it comes to stand there: the grass makes room */
    }
    GroundCell cells[36];
    double before[36];
    for (int32_t i = 0; i < 36; i++) {
        cells[i] = (GroundCell){ PROBE.ix - 3 + i % 6, PROBE.iy - 3 + i / 6 };
        before[i] = energy(fixture, cells[i], held);
    }
    double most_gained = -1;
    for (int32_t n = 0; n < 300; n++) {
        step_with(fixture, &person, held);
        for (int32_t i = 0; i < 36; i++) {
            const double now = energy(fixture, cells[i], held);
            most_gained = fmax(most_gained, now - before[i]);
            before[i] = now;
        }
    }
    printf("    most energy gained in a step %.1e of about 30\n", most_gained);
    CHECK(most_gained < 0.05);
}

TEST_F(Lawn, tufts_out_of_reach_are_not_touched) {
    grass_pluck(&fixture->grass, (Vec2){ 0.3f, 0.1f });
    const GroundRect box = { PROBE.ix - 6, PROBE.iy - 6, PROBE.ix + 7, PROBE.iy + 7 };
    const uint32_t before = hash_outside(fixture, box);
    const BodyProxy person = post_at(ground_cell_centre(PROBE), (Vec2){ 1, 0 });
    const GrassTread foot = foot_at(ground_cell_centre(PROBE), 40e3f);
    grass_step_bodies(&fixture->grass, &(GrassTouch){ &fixture->terrain, &person, 1, &foot, 1 },
                      SIM_DT_S);
    CHECK_INT(hash_outside(fixture, box), before);
    CHECK(lean_at(fixture, PROBE) > 1);
}

TEST_F(Lawn, body_that_flies_over_the_grass_does_not_bend_it) {
    const BodyProxy high = ball_at(ground_cell_centre(PROBE), 0.6f);
    step_with(fixture, &high, (Vec2){ 0, 0 });
    CHECK_NEAR(lean_at(fixture, PROBE), 0, 0);
    const BodyProxy low = ball_at(ground_cell_centre(PROBE), 0.3f);
    step_with(fixture, &low, (Vec2){ 0, 0 });
    CHECK(lean_at(fixture, PROBE) > 0.05);
    CHECK_NEAR(lying(fixture, PROBE), 0, 0);
}

/* on ground that rises to the east her foot is as high as the ground under it */
TEST_F(Lawn, slope_changes_nothing_of_who_is_touched) {
    for (int32_t i = 0; i < WORLD_POSTS * WORLD_POSTS; i++) {
        fixture->terrain.height[i] = 0.4f * (float)(i % WORLD_POSTS);
    }
    const Vec2 at = ground_cell_centre(PROBE);
    BodyProxy person = post_at(at, (Vec2){ 0, 0 });
    person.foot.z = 0.4f * at.x;
    step_with(fixture, &person, (Vec2){ 0, 0 });
    CHECK(lean_at(fixture, PROBE) > 1);
}

/* Ground that rises by 0.4 to the east, a stone of 15 cm on it. The tuft a cell further down has
 * the stone's middle 0.25 m over its foot, the one further up 0.05 m, and each leans towards it as
 * far as the tangent to the stone lets it: atan2(up, 0.25) + asin(0.15 / distance) from the ground.
 */
TEST_F(Lawn, tufts_up_and_down_the_hill_meet_a_stone_at_different_heights) {
    static const double UP_M[] = { 0.25, 0.05 };
    for (int32_t i = 0; i < WORLD_POSTS * WORLD_POSTS; i++) {
        fixture->terrain.height[i] = 0.4f * (float)(i % WORLD_POSTS);
    }
    const Vec2 at = ground_cell_centre(PROBE);
    BodyProxy stone = ball_at(at, 0.4f * at.x);
    stone.radius_m = 0.15f;
    for (int32_t k = 0; k < 2; k++) {
        const float towards = k == 0 ? 1 : -1;
        grass_pluck(&fixture->grass, (Vec2){ 0, 0 });
        for (int32_t i = 0; i < 600; i++) {
            step_with(fixture, &stone, (Vec2){ 1.0f * towards, 0 });
        }
        const GroundCell beside = { PROBE.ix - (int32_t)towards, PROBE.iy };
        const double tangent = atan2(UP_M[k], 0.25) + asin(0.15 / hypot(UP_M[k], 0.25));
        CHECK_NEAR(lean_at(fixture, beside), PI / 2 - tangent, 2e-3);
    }
}

/* far from her the grass has no sway to push, but it is trodden all the same */
TEST_F(Field, stone_rolls_through_sleeping_grass) {
    BodyProxy stone = ball_at(ground_cell_centre(SLEEPER), 0);
    stone.vel_mps.x = 2;
    grass_pluck(&fixture->grass, (Vec2){ 0.1f, 0 });
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step_with(fixture, &stone, (Vec2){ 0.1f, 0 });
        stone.foot.x += 2 * SIM_DT_S;
    }
    CHECK(lying(fixture, SLEEPER) > 0.5);
    CHECK(lying(fixture, (GroundCell){ SLEEPER.ix + 6, SLEEPER.iy }) > 0.5);
    float most = 0;
    for (int32_t i = 0; i < AWAKE_TUFTS; i++) {
        most = fmaxf(most, fabsf(fixture->grass.lean_x[i] - 0.1f));
    }
    CHECK_NEAR(most, 0, 1e-4);
}

/* what stays */

TEST_F(Lawn, tread_on_bare_ground_leaves_nothing) {
    const int32_t i = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    fixture->grass.cover[i] = 0;
    tread(fixture, foot_at(ground_cell_centre(PROBE), 60e3f));
    CHECK_INT(fixture->grass.lying[i], 0);
    CHECK_INT(fixture->grass.wear[i], 0);
}

TEST_F(Lawn, tread_of_40_kpa_lays_74_percent_flat_and_half_of_it_is_up_after_4_hours) {
    tread(fixture, foot_at(ground_cell_centre(PROBE), 40e3f));
    CHECK_NEAR(lying(fixture, PROBE), 0.736, 0.01);    /* 1 - exp(-40 / 30) */
    clock_set_time_scale(&fixture->clock, 3600);       /* a minute a step */
    for (int32_t minute = 0; minute < 250; minute++) { /* 6 h * ln 2 = 249.5 minutes */
        clock_step(&fixture->clock);
        ground_step(&fixture->grid, FOCUS, &fixture->clock);
        grass_step_trail(&fixture->grass, &fixture->clock);
    }
    CHECK_NEAR(lying(fixture, PROBE), 0.368, 0.01);
}

TEST_F(Lawn, harder_tread_lays_more_and_a_weaker_one_after_it_changes_nothing) {
    const Vec2 at = ground_cell_centre(PROBE);
    const int32_t i = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    tread(fixture, foot_at(at, 60e3f));
    const uint8_t strong = fixture->grass.lying[i], way = fixture->grass.lying_way[i];
    GrassTread weak = foot_at(at, 20e3f);
    weak.way_mps = (Vec2){ 0, -1 };
    step_with(fixture, NULL, (Vec2){ 0, 0 });
    step_with(fixture, NULL, (Vec2){ 0, 0 });
    tread(fixture, weak);
    CHECK_INT(fixture->grass.lying[i], strong);
    CHECK_INT(fixture->grass.lying_way[i], way);
    CHECK(1 - exp(-20.0 / 30) < lying(fixture, PROBE));
}

/* the wind bends the grass to the north: who goes east lays it east, who stands lays it north */
TEST_F(Lawn, shoots_lie_the_way_she_goes_or_where_she_stands_the_way_they_lean) {
    const float speeds_mps[] = { 1.35f, 0 };
    for (int32_t k = 0; k < 2; k++) {
        const GroundCell cell = { PROBE.ix + 8 * k, PROBE.iy };
        GrassTread foot = foot_at(ground_cell_centre(cell), 36e3f);
        foot.way_mps = (Vec2){ speeds_mps[k], 0 };
        for (int32_t i = 0; i < SIM_HZ; i++) {
            step_with(fixture, NULL, (Vec2){ 0, 0.6f });
        }
        tread(fixture, foot);
        const int32_t i = ground_index(&fixture->grid, cell.ix, cell.iy);
        const Vec2 lies = grass_way(fixture->grass.lying_way[i]);
        CHECK_NEAR(k == 0 ? lies.x : lies.y, 1, 0.02);
    }
}

TEST_F(Lawn, forty_treads_make_bare_ground_and_standing_still_is_only_one) {
    const Vec2 at = ground_cell_centre(PROBE);
    for (int32_t i = 0; i < 300; i++) {
        tread(fixture, foot_at(at, 25e3f));
    }
    CHECK_NEAR(wear(fixture, PROBE), 1.0 / 40, 0.5 / 255);
    for (int32_t i = 1; i < 20; i++) {
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        tread(fixture, foot_at(at, 25e3f));
    }
    CHECK_NEAR(wear(fixture, PROBE), 0.5, 0.05);
    for (int32_t i = 20; i < 42; i++) {
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        step_with(fixture, NULL, (Vec2){ 0, 0 });
        tread(fixture, foot_at(at, 25e3f));
    }
    CHECK_NEAR(wear(fixture, PROBE), 1, 0.02);
}

/* A foot that slides over a cell covers a sliver of it first, and wears it by all it covers: the
 * cells of the line whole, those beside it by half. The foot is 30 cm wide and catches the shoots
 * of 50 cm that stand up to 10 cm beside it. */
TEST_F(Lawn, twenty_walks_along_a_line_wear_half_of_the_grass_on_it) {
    const Vec2 middle = ground_cell_centre(PROBE);
    double worn = 0, worn_beside = 0;
    for (int32_t pass = 0; pass < 20; pass++) {
        GrassTread foot = foot_at((Vec2){ middle.x - 2, middle.y }, 36e3f);
        for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
            tread(fixture, foot);
            foot.at_m.x += 2 * SIM_DT_S;
        }
    }
    for (int32_t col = -4; col < 4; col++) {
        worn += wear(fixture, (GroundCell){ PROBE.ix + col, PROBE.iy }) / 8;
        worn_beside += wear(fixture, (GroundCell){ PROBE.ix + col, PROBE.iy + 1 }) / 8;
    }
    CHECK_NEAR(worn, 0.5, 0.02);
    CHECK_NEAR(worn_beside, 0.25, 0.015);
}

/* A stone of 5 cm radius: on a cap of 2 pi r * 1 mm its 1.4 kg are 43.7 kPa, which lays 77 % of
 * the shoots under it. In turf of 5 cm that is 12 of the 25 cm of a cell, in grass of 50 cm all of
 * it and a tenth of the cells beside it. */
TEST_F(Lawn, rolling_stone_leaves_a_track_that_is_narrow_in_turf) {
    static const struct {
        uint8_t length_cm;
        double middle, beside;
    } CASES[] = { { 5, 0.48, 0 }, { 50, 1, 0.1 } };
    const GroundCell north = { PROBE.ix, PROBE.iy + 1 }, south = { PROBE.ix, PROBE.iy - 1 };
    for (int32_t k = 0; k < 2; k++) {
        plant_evenly(&fixture->grass, CASES[k].length_cm, CASES[k].length_cm);
        for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
            BodyProxy stone = ball_at((Vec2){ 36 + 2 * (float)i * SIM_DT_S, 30.375f }, 0);
            stone.vel_mps.x = 2;
            step_with(fixture, &stone, (Vec2){ 0, 0 });
        }
        CHECK_NEAR(lying(fixture, PROBE), 0.767 * CASES[k].middle, 0.01);
        CHECK_NEAR(lying(fixture, north), 0.767 * CASES[k].beside, 0.01);
        CHECK_NEAR(lying(fixture, south), 0.767 * CASES[k].beside, 0.01);
    }
}

/* awake or asleep */

TEST_F(Field, trail_fades_on_sleeping_ground_as_it_does_on_awake_ground) {
    REQUIRE(!ground_rect_contains(fixture->grid.active, SLEEPER));
    tread(fixture, foot_at(ground_cell_centre(PROBE), 50e3f));
    tread(fixture, foot_at(ground_cell_centre(SLEEPER), 50e3f));
    const int32_t awake = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    const int32_t asleep = ground_index(&fixture->grid, SLEEPER.ix, SLEEPER.iy);
    fixture->grass.wear[awake] = fixture->grass.wear[asleep] = 200;
    CHECK_INT(fixture->grass.lying[asleep], fixture->grass.lying[awake]);
    clock_set_time_scale(&fixture->clock, 3600);
    for (int32_t minute = 0; minute < 9 * 60; minute++) {
        clock_step(&fixture->clock);
        ground_step(&fixture->grid, FOCUS, &fixture->clock);
        grass_step_trail(&fixture->grass, &fixture->clock);
    }
    CHECK_INT(fixture->grass.lying[awake], 242 - 96); /* 255 + 64 ln 0.81; 9 h of 256 ticks a day */
    (void)ground_prepare_write(
        &fixture->grid, (GroundRect){ SLEEPER.ix, SLEEPER.iy, SLEEPER.ix + 1, SLEEPER.iy + 1 });
    CHECK_NEAR(fixture->grass.lying[asleep], fixture->grass.lying[awake], 1);
    CHECK_NEAR(fixture->grass.wear[asleep], fixture->grass.wear[awake], 1);
}

TEST_F(Lawn, corners_of_the_awake_ground_rise_and_grow_too) {
    const GroundCell corners[] = { { LAWN.ix0, LAWN.iy0 }, { LAWN.ix1 - 1, LAWN.iy1 - 1 } };
    for (int32_t k = 0; k < 2; k++) {
        const int32_t i = ground_index(&fixture->grid, corners[k].ix, corners[k].iy);
        fixture->grass.wear[i] = fixture->grass.lying[i] = 200;
        grass_trail_catch_up(&fixture->grass, LAWN, 86400);
        CHECK_INT(fixture->grass.lying[i], 0);
        CHECK_NEAR(wear(fixture, corners[k]), 200 / 255.0 - 1 / 40.0, 0.01);
    }
}

TEST_F(Lawn, bare_ground_grows_over_in_forty_days) {
    const int32_t i = ground_index(&fixture->grid, PROBE.ix, PROBE.iy);
    fixture->grass.wear[i] = 255;
    grass_trail_catch_up(&fixture->grass, LAWN, 20.0f * 86400);
    CHECK_NEAR(wear(fixture, PROBE), 0.5, 0.01);
    grass_trail_catch_up(&fixture->grass, LAWN, 20.1f * 86400);
    CHECK_NEAR(wear(fixture, PROBE), 0, 0);
}

TEST_F(Field, tread_on_sleeping_ground_is_in_the_hash) {
    const uint32_t before = grass_hash(&fixture->grass);
    tread(fixture, foot_at(ground_cell_centre(SLEEPER), 50e3f));
    CHECK(grass_hash(&fixture->grass) != before);
}

/* of ground that sleeps the hash knows only what the treads left there */
TEST(way_and_wear_of_a_tread_on_sleeping_ground_are_in_the_hash) {
    uint32_t hashes[3];
    for (int32_t k = 0; k < 3; k++) {
        Lawn lawn;
        REQUIRE(field_setup(&lawn));
        GrassTread foot = foot_at(ground_cell_centre(SLEEPER), 50e3f);
        foot.way_mps = k == 1 ? (Vec2){ 0, 1 } : foot.way_mps;
        lawn.grass.wear[ground_index(&lawn.grid, SLEEPER.ix, SLEEPER.iy)] = k == 2 ? 90 : 0;
        tread(&lawn, foot);
        hashes[k] = grass_hash(&lawn.grass);
        lawn_teardown(&lawn);
    }
    CHECK(hashes[1] != hashes[0]);
    CHECK(hashes[2] != hashes[0]);
}

/* they decide how much the next step wears */
TEST_F(Lawn, treads_that_go_on_and_the_count_of_steps_are_in_the_hash) {
    Grass *grass = &fixture->grass;
    tread(fixture, foot_at(ground_cell_centre(PROBE), 50e3f));
    GrassTrodden *mark = &grass->trodden[grass_mark_index(PROBE)];
    const uint32_t before = grass_hash(grass);
    mark->covered *= 0.5f;
    CHECK(grass_hash(grass) != before);
    mark->covered *= 2;
    CHECK_INT(grass_hash(grass), before);
    mark->from_step++;
    CHECK(grass_hash(grass) != before);
    mark->from_step--;
    grass->step += 2; /* the tread is over */
    const uint32_t later = grass_hash(grass);
    CHECK(later != before);
    mark->covered = 0;
    CHECK_INT(grass_hash(grass), later);
}

TEST_F(Lawn, grass_after_a_walk_is_the_recorded_one) {
    walk(fixture, (Walk){ { 36, 29 }, { 1.2f, 0.5f }, LEG_RADIUS_M, PERSON_M }, 3);
    CHECK_GOLDEN("walk_of_3_seconds", grass_hash(&fixture->grass));
}

static bool lawn_setup(Lawn *fixture) {
    return start(fixture, LAWN);
}

static bool field_setup(Field *fixture) {
    return start(fixture, FIELD);
}

static void lawn_teardown(Lawn *fixture) {
    grass_shutdown(&fixture->grass);
    ground_shutdown(&fixture->grid);
    terrain_shutdown(&fixture->terrain);
}

/* uncut grass of 50 cm everywhere, upright */
static bool start(Lawn *lawn, GroundRect extent) {
    clock_init(&lawn->clock);
    if (!terrain_init(&lawn->terrain, WORLD_POSTS, WORLD_POSTS) ||
        !ground_init(&lawn->grid, extent, &lawn->clock) ||
        !grass_init(&lawn->grass, &lawn->grid, SEED)) {
        return false;
    }
    plant_evenly(&lawn->grass, 50, 50);
    lawn->grass.is_sown = true;
    ground_step(&lawn->grid, FOCUS, &lawn->clock);
    grass_step(&lawn->grass, SIM_DT_S);
    return true;
}

static BodyProxy post_at(Vec2 at, Vec2 vel_mps) {
    return (
        BodyProxy){ { at.x, at.y, 0 }, { vel_mps.x, vel_mps.y, 0 }, LEG_RADIUS_M, PERSON_M, 55 };
}

static BodyProxy ball_at(Vec2 at, float up_m) {
    return (BodyProxy){
        { at.x, at.y, up_m }, { 0, 0, 0 }, STONE_RADIUS_M, 2 * STONE_RADIUS_M, STONE_KG
    };
}

/* a step of the sway and of one body, or none, with all grass held at a lean as by the wind */
static void step_with(Lawn *lawn, const BodyProxy *body, Vec2 held_at) {
    grass_set_target(&lawn->grass, held_at);
    grass_step(&lawn->grass, SIM_DT_S);
    grass_step_bodies(
        &lawn->grass,
        &(GrassTouch){ .terrain = &lawn->terrain, .bodies = body, .body_count = body != NULL },
        SIM_DT_S);
}

static void walk(Lawn *lawn, Walk how, float for_s) {
    Vec2 at = how.from;
    for (int32_t i = 0; i < (int32_t)(for_s * SIM_HZ); i++) {
        BodyProxy body = post_at(at, how.vel_mps);
        body.radius_m = how.radius_m;
        body.height_m = how.height_m;
        step_with(lawn, &body, (Vec2){ 0, 0 });
        at = vec2_add(at, vec2_scale(how.vel_mps, SIM_DT_S));
    }
}

static void tread(Lawn *lawn, GrassTread how) {
    grass_step_bodies(&lawn->grass,
                      &(GrassTouch){ .terrain = &lawn->terrain, .treads = &how, .tread_count = 1 },
                      SIM_DT_S);
}

static GrassTread foot_at(Vec2 at, float pressure_pa) {
    return (GrassTread){ at, { 1, 0 }, 0.15f, pressure_pa };
}

/* of a rod with its foot at the origin that has nowhere to go back to */
static Vec2 beside(Vec2 lean, float length_m, const GrassObstacle *o) {
    return grass_lean_beside(&(GrassRod){ { 0, 0 }, length_m, lean, lean }, o);
}

/* how far the rod is inside the thing, from points along it: its own arithmetic, no formula of
 * grass_contact.h */
static double deepest_inside(Vec2 lean, float length_m, const GrassBeside *it) {
    const double over = hypot((double)lean.x, (double)lean.y), r = (double)it->radius_m;
    const double across = over > 0 ? sin(over) / over : 1;
    double deepest = 0;
    for (int32_t i = 0; i <= 200; i++) {
        const double s = (double)length_m * i / 200;
        const double x = s * across * (double)lean.x - (double)it->to_axis_m.x;
        const double y = s * across * (double)lean.y - (double)it->to_axis_m.y;
        const double up = s * cos(over) - (double)it->centre_up_m;
        const double off = it->is_post && up > 0 ? hypot(x, y) : sqrt(x * x + y * y + up * up);
        deepest = fmax(deepest, r - off);
    }
    return deepest;
}

static double lying(const Lawn *lawn, GroundCell cell) {
    const int32_t i = ground_index(&lawn->grid, cell.ix, cell.iy);
    return (double)grass_lying_share(lawn->grass.lying[i]);
}

static double wear(const Lawn *lawn, GroundCell cell) {
    return lawn->grass.wear[ground_index(&lawn->grid, cell.ix, cell.iy)] / 255.0;
}

static double lean_at(const Lawn *lawn, GroundCell cell) {
    return (double)vec2_len(grass_sway_at(&lawn->grass, cell).lean_rad);
}

static double energy(const Lawn *lawn, GroundCell cell, Vec2 held_at) {
    const GrassSway sway = grass_sway_at(&lawn->grass, cell);
    const double w = 2 * PI * 0.8 / 0.5; /* GRASS_SWAY_MPS over the length */
    const double off = (double)vec2_len(vec2_sub(sway.lean_rad, held_at));
    const double rate = (double)vec2_len(sway.rate_rad_s);
    return (rate * rate + w * w * off * off) / 2;
}

static uint32_t hash_outside(const Lawn *lawn, GroundRect box) {
    uint32_t hash = 0;
    for (int32_t iy = LAWN.iy0; iy < LAWN.iy1; iy++) {
        for (int32_t ix = LAWN.ix0; ix < LAWN.ix1; ix++) {
            const GroundCell cell = { ix, iy };
            if (!ground_rect_contains(box, cell)) {
                const GrassSway sway = grass_sway_at(&lawn->grass, cell);
                const int32_t i = ground_index(&lawn->grid, ix, iy);
                uint32_t words[5];
                memcpy(words, &sway, 4 * sizeof words[0]);
                words[4] = (uint32_t)(lawn->grass.lying[i] << 8 | lawn->grass.wear[i]);
                for (int32_t w = 0; w < 5; w++) {
                    hash = hash * 31 + words[w];
                }
            }
        }
    }
    return hash;
}
