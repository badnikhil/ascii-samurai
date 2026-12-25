#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "grass_bodies.h"
#include "grass_bodies_fixture.h"
#include "grass_contact.h"
#include "grass_fixture.h"
#include "rng.h"

#define PI 3.14159265358979
#define DEG (180 / PI)

static double deepest_inside(Vec2 lean, float length_m, const GrassBeside *it);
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
