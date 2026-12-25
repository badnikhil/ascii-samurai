/* how the hero gets her speed: starting, stopping, curves, slopes, sliding, and what a stone does
 * to her. The expected numbers are worked out from the forces: a gap d between the speed she has
 * and the one she wants closes evenly at mu g while that is less than d / tau, then as exp(-t /
 * tau). */
#include "check.h"

#include <math.h>

#include "clock.h"
#include "hero.h"
#include "physics_constants.h"
#include "sim.h"

#define POSTS 128
#define MIDDLE_M 64.0f
#define GRASS_FRICTION 0.65f /* SURFACE_SHORT_GRASS */
#define WALK_TAU_S 0.25f
#define RUN_TAU_S 0.6f
#define STEP_S SIM_DT_S
#define LONG_STEPS (6 * SIM_HZ)

static const Vec2 SLANT = { 0.6f, -0.8f }; /* along no axis */

typedef struct { /* her alone on a plane that rises to the north, on ground of one friction */
    Terrain terrain;
    Colliders colliders; /* none */
    SurfaceProps props;
    Entity body;
    Hero hero;
    float dt_s;
} Walker;

typedef struct {
    Sim sim;
} Field;

typedef struct {
    float width_m, slowest_mps;
} Bow;

static bool walker_setup(Walker *w);
static void walker_teardown(Walker *w);
static bool field_setup(Field *f);
static void field_teardown(Field *f);
static void tilt(Terrain *t, float rise);
static float slope_of(float degrees);
static Input keys(float east, float north);
static Input run_keys(float east, float north);
static void step(Walker *w, const Input *in, int32_t steps);
static float speed(const Walker *w);
static float seconds_until_speed(Walker *w, const Input *in, float mps);
static Bow turn_about(Walker *w, float mps);
static float settled_speed(float rise, bool uphill, bool runs);
static Entity *she(Field *f);
static float along(Vec3 v, Vec2 way);
static Vec3 ball_at(const Field *f, BodyId ball);
static Vec3 ball_vel(const Field *f, BodyId ball);
static void field_step(Field *f, const Input *in, int32_t steps);
static BodyId add_ball(Field *f, Vec3 at, float mass_kg, Vec3 vel_mps);

FIXTURE(Walker, walker_setup, walker_teardown)
FIXTURE(Field, field_setup, field_teardown)

/* the step the key goes down in */
TEST_F(Walker, first_step_with_a_key_already_moves_her) {
    Input east = keys(1, 0);
    step(fixture, &east, 1);
    CHECK_NEAR(fixture->body.vel.x, HERO_WALK_MPS * (1 - expf(-STEP_S / WALK_TAU_S)), 1e-5);
    CHECK(fixture->body.pos.x > MIDDLE_M);
}

/* 1 - exp(-3) is 95 % */
TEST_F(Walker, she_walks_after_three_time_constants) {
    Input east = keys(1, 0);
    CHECK_NEAR(seconds_until_speed(fixture, &east, 0.95f * HERO_WALK_MPS), 3 * WALK_TAU_S, STEP_S);
}

/* 4.5 m/s in 0.6 s is more than the grass holds: evenly at mu g at first */
TEST_F(Walker, she_runs_as_soon_as_the_grass_lets_her) {
    const float grip = GRASS_FRICTION * GRAVITY_MPS2, eases_from = grip * RUN_TAU_S;
    const float theory_s =
        (HERO_RUN_MPS - eases_from) / grip + RUN_TAU_S * logf(eases_from / (0.05f * HERO_RUN_MPS));
    Input east = run_keys(1, 0);
    CHECK_NEAR(seconds_until_speed(fixture, &east, 0.95f * HERO_RUN_MPS), theory_s, STEP_S);
}

/* d' = -(3 + d): ln(1 + v / 3) seconds and v - 3 t metres; her place lags half a step's change */
TEST_F(Walker, she_stops_from_a_walk_within_a_step_of_hers) {
    fixture->body.vel.x = HERO_WALK_MPS;
    Input none = keys(0, 0);
    const float theory_s = logf(1 + HERO_WALK_MPS / 3);
    CHECK_NEAR(seconds_until_speed(fixture, &none, 0), theory_s, STEP_S);
    CHECK_NEAR(fixture->body.pos.x - MIDDLE_M,
               HERO_WALK_MPS - 3 * theory_s - HERO_WALK_MPS * STEP_S / 2, 2e-3);
    CHECK_NEAR(fixture->body.vel.x, 0, 0);
}

/* at mu g down to where d + 3 is less */
TEST_F(Walker, she_takes_a_moment_to_stop_from_a_run) {
    fixture->body.vel.x = HERO_RUN_MPS;
    Input none = keys(0, 0);
    const float grip = GRASS_FRICTION * GRAVITY_MPS2, eases_from = grip - 3;
    const float evenly_s = (HERO_RUN_MPS - eases_from) / grip, easing_s = logf(grip / 3);
    CHECK_NEAR(seconds_until_speed(fixture, &none, 0), evenly_s + easing_s, STEP_S);
    CHECK_NEAR(fixture->body.pos.x - MIDDLE_M,
               evenly_s * (HERO_RUN_MPS + eases_from) / 2 + eases_from - 3 * easing_s -
                   HERO_RUN_MPS * STEP_S / 2,
               2e-3);
}

TEST_F(Walker, no_stop_is_shorter_than_friction_allows) {
    const float FRICTIONS[] = { 0.05f, 0.3f, 0.55f };
    Input none = keys(0, 0);
    for (int32_t i = 0; i < 3; i++) {
        fixture->props.friction = FRICTIONS[i];
        entity_place(&fixture->body, (Vec3){ 20, MIDDLE_M, 0 });
        fixture->body.vel.x = HERO_RUN_MPS;
        seconds_until_speed(fixture, &none, 0);
        const float braked_m = fixture->body.pos.x - 20 + HERO_RUN_MPS * STEP_S / 2;
        const float least_m = HERO_RUN_MPS * HERO_RUN_MPS / (2 * FRICTIONS[i] * GRAVITY_MPS2);
        CHECK(braked_m >= 0.999f * least_m);
        CHECK(braked_m <= 1.5f * least_m);
    }
}

/* r = v^3 / |v x a|, never under v^2 / (mu g): 6.9 m at 4.5 m/s on mu 0.3 */
TEST_F(Walker, no_curve_is_tighter_than_friction_allows) {
    fixture->props.friction = 0.3f;
    const float grip = 0.3f * GRAVITY_MPS2;
    Input east = run_keys(1, 0), north = run_keys(0, 1);
    step(fixture, &east, LONG_STEPS);
    float most_mps2 = 0;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        const Vec3 before = fixture->body.vel;
        step(fixture, &north, 1);
        const Vec3 after = fixture->body.vel;
        most_mps2 = fmaxf(most_mps2, hypotf(after.x - before.x, after.y - before.y) * SIM_HZ);
        if (i == 0) {
            const float across = fabsf(before.x * after.y - before.y * after.x) * SIM_HZ;
            CHECK(HERO_RUN_MPS * HERO_RUN_MPS * HERO_RUN_MPS / across >= 6.88f);
        }
    }
    CHECK_NEAR(most_mps2, grip, 1e-3);
}

TEST_F(Walker, she_turns_about_on_the_spot_from_a_walk_and_in_a_bow_from_a_run) {
    const Bow walking = turn_about(fixture, HERO_WALK_MPS),
              running = turn_about(fixture, HERO_RUN_MPS);
    CHECK_NEAR(walking.width_m, 0, 1e-3);
    CHECK_NEAR(running.width_m, 1.39, 0.05);
    CHECK(running.slowest_mps > 1.3f); /* she never stands in it */
    hero_init(&fixture->hero);
    fixture->props.friction = 0.3f; /* wet clay */
    CHECK(turn_about(fixture, HERO_RUN_MPS).width_m > 1.5f * running.width_m);
}

/* the first to her left, the next back to the other side of the world */
TEST_F(Walker, bows_go_to_the_two_sides_by_turns) {
    CHECK(turn_about(fixture, HERO_RUN_MPS).width_m > 1);
    CHECK(turn_about(fixture, HERO_RUN_MPS).width_m < -1);
    CHECK(turn_about(fixture, HERO_RUN_MPS).width_m > 1);
}

/* 30 degrees off straight about, to her left and then twice to her right */
TEST_F(Walker, a_bow_goes_to_the_side_the_key_points_to) {
    for (int32_t i = 0; i < 3; i++) {
        const float side = i == 0 ? 1.0f : -1.0f;
        Input key = run_keys(-cosf(PI_F / 6), side * sinf(PI_F / 6));
        entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
        fixture->body.vel.x = HERO_RUN_MPS;
        step(fixture, &key, SIM_HZ);
        CHECK(side * (fixture->body.pos.y - MIDDLE_M) > 1);
    }
}

/* 20 s of opposite keys, each held for 0.15 to 2.45 s, at a run and a sprint: across them she is
 * never farther off than a bow */
TEST_F(Walker, opposite_keys_by_turns_do_not_lead_her_aside) {
    const Vec2 LINES[] = { { 1, 0 }, { 0.6f, -0.8f } };
    float farthest_m = 0, bows_m = 0;
    for (int32_t held = 9; held < 150; held += 6) {
        for (int32_t i = 0; i < 4; i++) {
            const Vec2 way = LINES[i / 2];
            entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
            hero_init(&fixture->hero);
            fixture->hero.pace.run_mps = i % 2 ? HERO_SPRINT_MPS : HERO_RUN_MPS;
            for (int32_t k = 0; k < 20 * SIM_HZ; k++) {
                const float sign = k / held % 2 ? -1.0f : 1.0f;
                Input in = run_keys(sign * way.x, sign * way.y);
                step(fixture, &in, 1);
                const float off_m = (fixture->body.pos.y - MIDDLE_M) * way.x -
                                    (fixture->body.pos.x - MIDDLE_M) * way.y;
                farthest_m = fmaxf(farthest_m, fabsf(off_m));
                bows_m = held < 30 ? farthest_m : bows_m;
            }
        }
    }
    CHECK_NEAR(bows_m, 0, 1e-2); /* under half a second there is no bow at all */
    CHECK(farthest_m < 1.7f);
}

/* to dodge or to brake: she stays on her line and is slower by 0.2 s of grip */
TEST_F(Walker, a_moment_of_the_opposite_key_only_brakes_a_run) {
    Input east = run_keys(1, 0), west = run_keys(-1, 0);
    fixture->body.vel.x = HERO_RUN_MPS;
    step(fixture, &west, 12);
    CHECK_NEAR(fixture->body.vel.x, HERO_RUN_MPS - 0.2f * GRASS_FRICTION * GRAVITY_MPS2, 1e-3);
    step(fixture, &east, 2 * SIM_HZ);
    CHECK_NEAR(fixture->body.pos.y, MIDDLE_M, 1e-3);
}

TEST_F(Walker, diagonal_is_as_fast_as_straight_and_half_a_stick_half_as_fast) {
    Input diagonal = keys(1, 1), half = keys(0.5f, 0);
    step(fixture, &diagonal, LONG_STEPS);
    CHECK_NEAR(speed(fixture), HERO_WALK_MPS, 1e-4);
    CHECK_NEAR(fixture->body.vel.x, fixture->body.vel.y, 1e-6);
    step(fixture, &half, LONG_STEPS);
    CHECK_NEAR(speed(fixture), HERO_WALK_MPS / 2, 1e-4);
}

/* one step of 1/30 s, two of 1/60 or eight of 1/240 */
TEST_F(Walker, speed_does_not_depend_on_the_length_of_the_step) {
    const int32_t RATES_HZ[] = { 30, 60, 240 };
    Input run = run_keys(1, 0), none = keys(0, 0);
    float running_mps[3], stopping_mps[3];
    for (int32_t i = 0; i < 3; i++) {
        fixture->dt_s = 1 / (float)RATES_HZ[i];
        entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
        step(fixture, &run, RATES_HZ[i] * 3 / 5);
        running_mps[i] = speed(fixture);
        step(fixture, &none, RATES_HZ[i] * 3 / 10);
        stopping_mps[i] = speed(fixture);
    }
    CHECK(stopping_mps[0] > 0.5f && stopping_mps[0] < running_mps[0] - 1);
    for (int32_t i = 1; i < 3; i++) {
        CHECK_NEAR(running_mps[i], running_mps[0], 1e-4);
        CHECK_NEAR(stopping_mps[i], stopping_mps[0], 1e-4);
    }
}

TEST_F(Walker, shift_held_is_a_steady_run) {
    Input press = run_keys(1, 0), run = press;
    press.pressed[ACT_RUN] = true;
    step(fixture, &press, 1);
    step(fixture, &run, 6 * SIM_HZ);
    CHECK_NEAR(speed(fixture), HERO_RUN_MPS, 0.01);
}

/* the second press within 0.35 s of the first; a third of a second later it is a run again */
TEST_F(Walker, shift_tapped_twice_and_held_is_a_sprint) {
    const int32_t APART_STEPS[] = { 12, 20, 22, 40 };
    for (int32_t i = 0; i < 4; i++) {
        hero_init(&fixture->hero);
        entity_place(&fixture->body, (Vec3){ 20, MIDDLE_M, 0 });
        Input press = run_keys(1, 0), run = press, walk = keys(1, 0);
        press.pressed[ACT_RUN] = true;
        step(fixture, &press, 1);
        step(fixture, &walk, APART_STEPS[i] - 1);
        step(fixture, &press, 1);
        step(fixture, &run, 6 * SIM_HZ);
        CHECK_NEAR(speed(fixture), i < 2 ? HERO_SPRINT_MPS : HERO_RUN_MPS, 0.01);
        step(fixture, &walk, 1); /* let go: over */
        step(fixture, &run, 3 * SIM_HZ);
        CHECK_NEAR(speed(fixture), HERO_RUN_MPS, 0.03);
    }
}

TEST_F(Walker, a_sprint_slower_than_the_run_is_none) {
    fixture->hero.pace.sprint_mps = 2.5f;
    fixture->hero.sprints = true;
    Input run = run_keys(1, 0);
    step(fixture, &run, LONG_STEPS);
    CHECK_NEAR(speed(fixture), HERO_RUN_MPS, 1e-3);
}

/* a key held for 1 to 15 steps where she faces, at 60 and at 240 steps a second */
TEST_F(Walker, a_tap_is_one_short_step) {
    for (int32_t held = 1; held <= 15; held += 2) {
        for (int32_t rate = 1; rate <= 4; rate += 3) {
            fixture->dt_s = STEP_S / (float)rate;
            entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
            hero_init(&fixture->hero);
            Input east = keys(1, 0), none = keys(0, 0);
            step(fixture, &east, held * rate);
            step(fixture, &none, SIM_HZ * rate);
            CHECK_NEAR(fixture->body.pos.x - MIDDLE_M, 0.25, 0.015);
            CHECK_NEAR(speed(fixture), 0, 0);
        }
    }
}

/* the step a tap begins is the first of the walk: until the key is let go nothing differs, and let
 * go later than that she stops at once */
TEST_F(Walker, a_held_key_goes_from_the_step_into_the_walk_without_a_hitch) {
    Input east = keys(1, 0), none = keys(0, 0);
    float before_mps = 0;
    for (int32_t i = 1; i <= SIM_HZ; i++) {
        step(fixture, &east, 1);
        const float theory_mps = HERO_WALK_MPS * (1 - expf(-(float)i * STEP_S / WALK_TAU_S));
        CHECK_NEAR(speed(fixture), theory_mps, 1e-4);
        before_mps = speed(fixture);
    }
    step(fixture, &none, 1);
    CHECK(speed(fixture) < before_mps - 2.9f * STEP_S);
}

/* facing east: to the side is a turn and a step, west and beside it only a turn */
TEST_F(Walker, a_tap_behind_her_turns_her_on_the_spot) {
    for (int32_t eighth = 1; eighth < 8; eighth++) {
        const float angle = (float)eighth * PI_F / 4;
        Input there = keys(cosf(angle), sinf(angle)), none = keys(0, 0);
        entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
        hero_init(&fixture->hero);
        step(fixture, &there, 4);
        step(fixture, &none, SIM_HZ);
        const float went_m = hypotf(fixture->body.pos.x - MIDDLE_M, fixture->body.pos.y - MIDDLE_M);
        const bool is_behind = eighth >= 3 && eighth <= 5;
        CHECK_NEAR(went_m, is_behind ? 0.03f : 0.25f, 0.015);
        CHECK_NEAR(remainderf(fixture->hero.heading_rad - angle, TAU_F), 0, 1e-2);
        step(fixture, &there, 4); /* now it is ahead */
        step(fixture, &none, SIM_HZ);
        CHECK_NEAR(hypotf(fixture->body.pos.x - MIDDLE_M, fixture->body.pos.y - MIDDLE_M),
                   went_m + 0.25f, 0.015);
    }
}

/* a stick springs back over a few steps, and its last touch is weak and may point anywhere */
TEST_F(Walker, a_stick_let_go_does_not_make_her_creep) {
    for (int32_t i = 1; i <= 4; i++) {
        Input stick = keys(1 / (float)i, 0.02f * (float)i);
        step(fixture, &stick, 2);
    }
    Input none = keys(0, 0);
    CHECK(seconds_until_speed(fixture, &none, 0) < 0.6f);
    CHECK_NEAR(fixture->body.pos.x - MIDDLE_M, 0.25, 0.02);
}

/* Two posts leave 5 mm less than she is wide. At her own pace, which begins with 1.5 mm a step, she
 * walks into the gap from several sides, stops there, and the key back takes her out. */
TEST_F(Field, she_comes_out_of_a_gap_that_is_too_narrow) {
    for (int32_t i = -1; i <= 1; i += 2) {
        const float aside_m = (float)i * (HERO_RADIUS_M + 0.15f - 0.0025f);
        const Shape post = shape_post((Vec3){ MIDDLE_M + 1, MIDDLE_M + aside_m, 0 }, 0.15f, 3);
        REQUIRE(colliders_add(&fixture->sim.colliders, &post, &SURFACE_WOOD) != COLLIDER_NONE);
    }
    for (int32_t i = -10; i <= 10; i++) {
        sim_place_hero(&fixture->sim, (Vec2){ MIDDLE_M, MIDDLE_M });
        Input in = keys(1, 0.03f * (float)i), back = keys(-1, 0);
        field_step(fixture, &in, 3 * SIM_HZ);
        CHECK(she(fixture)->pos.x < MIDDLE_M + 1.1f);
        const float from_x = she(fixture)->pos.x;
        field_step(fixture, &back, SIM_HZ);
        CHECK(she(fixture)->pos.x < from_x - 0.7f);
    }
}

TEST_F(Field, a_step_against_a_wall_is_over_at_once) {
    Shape wall =
        shape_wall((Vec3){ MIDDLE_M + HERO_RADIUS_M + 0.1f, MIDDLE_M, 0 }, (Vec2){ 0.1f, 2 }, 3);
    REQUIRE(colliders_add(&fixture->sim.colliders, &wall, &SURFACE_WOOD) != COLLIDER_NONE);
    Input east = keys(1, 0), none = keys(0, 0);
    field_step(fixture, &east, 3);
    field_step(fixture, &none, 2);
    CHECK_NEAR(vec2_len(fixture->sim.hero.step_to), 0, 0);
}

/* exp(-3.5 (s + 0.05)) / exp(-0.175) */
TEST(slope_factor_is_toblers) {
    CHECK_NEAR(hero_slope_factor(0), 1, 1e-6);
    CHECK_NEAR(hero_slope_factor(slope_of(10)), 0.54, 0.01);
    CHECK_NEAR(hero_slope_factor(slope_of(20)), 0.28, 0.01);
    CHECK_NEAR(hero_slope_factor(-slope_of(20)), 0.397, 0.001);
    CHECK_NEAR(hero_slope_factor(-0.05f), exp(0.175), 1e-5); /* 6 km/h against 5.04 */
    CHECK(hero_slope_factor(-0.04f) < hero_slope_factor(-0.05f));
    CHECK(hero_slope_factor(-0.06f) < hero_slope_factor(-0.05f));
}

/* 1.2 times the work of a road in grass of 0.4 m, 1.5 times in 1 m, and power ~ speed^2 */
/* On a flight of 0.21 on 0.36 people walk 0.5 m a second (Fruin 1971); a step costs the time of its
 * height at 0.46 m a second, at any pace that much less. */
TEST(steps_factor_is_that_of_stairs) {
    CHECK_NEAR(hero_steps_factor(0), 1, 0);
    CHECK_NEAR(HERO_WALK_MPS * hero_steps_factor(0.21f / 0.36f), 0.5, 0.01);
    CHECK_NEAR(HERO_WALK_MPS * hero_steps_factor(-0.21f / 0.36f), 0.5, 0.01);
}

/* over one step onto a wide floor, against the same way on the level */
TEST_F(Field, a_step_costs_the_time_of_its_height) {
    static const float HIGH_M[] = { 0.095f, 0.21f, 0.42f };
    Sim *sim = &fixture->sim;
    const Input east = keys(1, 0);
    float level_s = 0;
    for (int32_t i = -1; i < 3; i++) {
        const float x = MIDDLE_M, y = MIDDLE_M;
        ColliderId id = COLLIDER_NONE;
        if (i >= 0) {
            const Shape block = shape_wall((Vec3){ x + 3, y, 0 }, (Vec2){ 3, 1 }, HIGH_M[i]);
            id = colliders_add(&sim->colliders, &block, &SURFACE_WOOD);
            REQUIRE(id != COLLIDER_NONE);
        }
        sim_place_hero(sim, (Vec2){ x - 2, y });
        int32_t steps = 0;
        while (she(fixture)->pos.x < x + 2 && steps < 20 * SIM_HZ) {
            field_step(fixture, &east, 1);
            steps++;
        }
        const float took_s = (float)steps * SIM_DT_S;
        if (i < 0) {
            level_s = took_s;
            continue;
        }
        /* she does not brake at once, so she is over a single one a little sooner */
        const float share = (took_s - level_s) * 0.46f / HIGH_M[i];
        CHECK(share > 0.65f && share < 1.05f);
        CHECK_NEAR(she(fixture)->pos.z, HIGH_M[i], 1e-4);
        colliders_remove(&sim->colliders, id);
    }
}

/* ... and on a flight long enough she goes at the pace of stairs, up and down */
TEST_F(Field, up_a_long_flight_she_goes_at_the_pace_of_stairs) {
    enum { STEPS = 12 };
    Sim *sim = &fixture->sim;
    const float x = MIDDLE_M, y = MIDDLE_M;
    for (int32_t i = 0; i < STEPS; i++) {
        const float half_m = (2 * STEPS - 1) * 0.18f - 0.36f * (float)i + 0.18f;
        const Shape step =
            shape_wall((Vec3){ x, y, 0 }, (Vec2){ half_m, 1 }, 0.21f * (float)(i + 1));
        REQUIRE(colliders_add(&sim->colliders, &step, &SURFACE_WOOD) != COLLIDER_NONE);
    }
    const float half_m = (2 * STEPS - 1) * 0.18f + 0.18f;
    sim_place_hero(sim, (Vec2){ x - half_m - 0.5f, y });
    const Input east = keys(1, 0);
    float from_s[2] = { 0, 0 }, to_s[2] = { 0, 0 };
    for (int32_t i = 0; i < 40 * SIM_HZ; i++) {
        field_step(fixture, &east, 1);
        const float at = she(fixture)->pos.x - x, now_s = (float)i * SIM_DT_S;
        for (int32_t way = 0; way < 2; way++) {
            const float from = way ? 1.0f : 1.0f - half_m;
            from_s[way] = at < from ? now_s : from_s[way];
            to_s[way] = at < from + half_m - 2 ? now_s : to_s[way];
        }
    }
    CHECK_NEAR((half_m - 2) / (to_s[0] - from_s[0]), 0.5, 0.02);
    CHECK_NEAR((half_m - 2) / (to_s[1] - from_s[1]), 0.5, 0.02);
}

TEST(grass_factor_keeps_her_power) {
    CHECK_NEAR(hero_grass_factor(0), 1, 0);
    CHECK_NEAR(hero_grass_factor(0.4f), 1 / sqrt(1.2), 1e-5);
    CHECK_NEAR(hero_grass_factor(1), 1 / sqrt(1.5), 1e-5);
}

TEST(she_is_slower_uphill_and_careful_downhill) {
    CHECK_NEAR(settled_speed(slope_of(10), true, false), 0.539 * 1.35, 2e-3);
    CHECK_NEAR(settled_speed(slope_of(20), true, true), 0.280 * 4.5, 3e-3);
    CHECK_NEAR(settled_speed(slope_of(20), false, true), 0.397 * 4.5, 3e-3);
    CHECK_NEAR(settled_speed(0.05f, false, false), 1.191 * 1.35, 2e-3);
}

/* gravity takes g sin of her grip: a = g cos^2 (mu - tan), 2.48 m/s^2 instead of up to 6.38 */
TEST_F(Walker, she_needs_longer_to_stop_downhill) {
    const float rise = slope_of(20), cos_sq = 1 / (1 + rise * rise);
    tilt(&fixture->terrain, rise);
    entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
    fixture->body.vel.y = -HERO_RUN_MPS;
    Input none = keys(0, 0);
    CHECK_NEAR(seconds_until_speed(fixture, &none, 0),
               HERO_RUN_MPS / (GRAVITY_MPS2 * cos_sq * (GRASS_FRICTION - rise)), STEP_S);
}

/* mu 0.65 holds up to 33 degrees */
TEST_F(Walker, she_stands_where_friction_holds_and_slides_where_it_does_not) {
    Input none = keys(0, 0);
    for (int32_t degrees = 30; degrees <= 42; degrees += 4) {
        const float rise = slope_of((float)degrees), cos_sq = 1 / (1 + rise * rise);
        const float theory_mps2 = fmaxf(GRAVITY_MPS2 * cos_sq * (rise - GRASS_FRICTION), 0);
        tilt(&fixture->terrain, rise);
        entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
        step(fixture, &none, SIM_HZ);
        CHECK_NEAR(fixture->body.vel.y, -theory_mps2, 2e-3);
        CHECK_NEAR(fixture->body.vel.x, 0, 0);
        CHECK((fixture->body.pos.y == MIDDLE_M) == (theory_mps2 == 0));
    }
}

TEST_F(Walker, she_cannot_run_up_what_does_not_hold_her) {
    const float rise = slope_of(40);
    tilt(&fixture->terrain, rise);
    entity_place(&fixture->body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
    fixture->body.vel.y = HERO_RUN_MPS;
    Input north = run_keys(0, 1);
    float highest_m = 0;
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        step(fixture, &north, 1);
        highest_m = fmaxf(highest_m, fixture->body.pos.y - MIDDLE_M);
    }
    CHECK(highest_m < 3);
    CHECK(fixture->body.vel.y < -1);
}

TEST_F(Walker, nothing_pushes_her_in_the_air) {
    fixture->body.vel = (Vec3){ 3, 0, 4 };
    fixture->body.grounded = false;
    Input back = run_keys(-1, 0);
    step(fixture, &back, 20);
    CHECK(!fixture->body.grounded);
    CHECK_NEAR(fixture->body.vel.x, 3, 0);
    CHECK_NEAR(fixture->hero.heading_rad, 0, 0);
}

/* standing: at 7 rad/s down to 0.7 rad, then easing over 0.1 s; straight about goes left */
TEST_F(Walker, she_turns_to_the_key_at_a_limited_rate) {
    Input west = keys(-1, 0);
    step(fixture, &west, 1);
    CHECK_NEAR(hero_motion(&fixture->hero, &fixture->body).turn_radps, 7, 1e-3);
    CHECK_NEAR(fixture->hero.heading_rad, 7 * STEP_S, 1e-5);
    CHECK_NEAR(fabsf(fixture->hero.facing_rad), PI_F, 1e-6); /* the head may go ahead */
    int32_t steps = 1;
    while (fabsf(remainderf(fixture->hero.heading_rad - PI_F, TAU_F)) > 0.07f && steps < SIM_HZ) {
        step(fixture, &west, 1);
        steps++;
    }
    CHECK_NEAR((float)steps * STEP_S, (PI_F - 0.7f) / 7 + 0.1f * logf(10), 1.5f * STEP_S);
}

TEST_F(Walker, she_keeps_facing_the_way_she_went) {
    Input west = keys(-1, 0), none = keys(0, 0);
    step(fixture, &west, 2 * SIM_HZ);
    step(fixture, &none, SIM_HZ);
    CHECK_NEAR(fabsf(fixture->hero.facing_rad), PI_F, 1e-3);
    CHECK_NEAR(fabsf(fixture->hero.heading_rad), PI_F, 1e-2);
}

TEST_F(Walker, straight_about_is_to_the_left_from_every_side) {
    const Vec2 WAYS[] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    for (int32_t i = 0; i < 4; i++) {
        Input there = keys(WAYS[i].x, WAYS[i].y), back = keys(-WAYS[i].x, -WAYS[i].y);
        step(fixture, &there, 2 * SIM_HZ);
        step(fixture, &back, 1);
        CHECK(fixture->hero.turn_radps > 6);
    }
}

TEST_F(Walker, at_a_run_she_faces_the_way_she_goes) {
    Input east = run_keys(1, 0), north = run_keys(0, 1);
    step(fixture, &east, LONG_STEPS);
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step(fixture, &north, 1);
        const float goes_rad = atan2f(fixture->body.vel.y, fixture->body.vel.x);
        CHECK_NEAR(fixture->hero.heading_rad, goes_rad, 0.2); /* 0.1 s behind */
    }
    CHECK_NEAR(fixture->hero.heading_rad, PI_F / 2, 0.06);
}

/* round the bow she looks along it, and to the key's way once she is slower than 1.5 m/s */
TEST_F(Walker, she_looks_along_her_bow) {
    Input west = run_keys(-1, 0);
    fixture->body.vel.x = HERO_RUN_MPS;
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step(fixture, &west, 1);
        const Vec3 vel = fixture->body.vel;
        const float looks_rad = speed(fixture) > 1.5f ? atan2f(vel.y, vel.x) : PI_F;
        CHECK_NEAR(remainderf(fixture->hero.facing_rad - looks_rad, TAU_F), 0, 1e-5);
    }
}

/* v turns at a / v: what she has to lean against in a curve */
TEST_F(Walker, motion_tells_the_push_of_starts_and_curves) {
    Input east = run_keys(1, 0), north_east = run_keys(1, 1);
    const float grip = GRASS_FRICTION * GRAVITY_MPS2;
    step(fixture, &east, 1);
    HeroMotion m = hero_motion(&fixture->hero, &fixture->body);
    CHECK_NEAR(m.accel_mps2.x, grip, 1e-3);
    step(fixture, &east, LONG_STEPS);
    m = hero_motion(&fixture->hero, &fixture->body);
    CHECK_NEAR(vec2_len(m.accel_mps2), 0, 1e-2);
    CHECK_NEAR(m.vel.x, HERO_RUN_MPS, 0.01);
    step(fixture, &north_east, 6);
    m = hero_motion(&fixture->hero, &fixture->body);
    CHECK_NEAR(vec2_len(m.accel_mps2), grip, 1e-2);
    const float across = (m.vel.x * m.accel_mps2.y - m.vel.y * m.accel_mps2.x);
    const float bends_radps =
        across / vec2_dot((Vec2){ m.vel.x, m.vel.y }, (Vec2){ m.vel.x, m.vel.y });
    CHECK(m.turn_radps > 0.5f * bends_radps && m.turn_radps < bends_radps);
}

TEST_F(Field, on_a_block_she_stands_level_whatever_the_ground_under_it) {
    Sim *sim = &fixture->sim;
    const float rise = slope_of(40);
    tilt(&sim->terrain, rise);
    Shape block = shape_wall((Vec3){ MIDDLE_M, MIDDLE_M, 0 }, (Vec2){ 1, 1 }, rise * MIDDLE_M + 2);
    REQUIRE(colliders_add(&sim->colliders, &block, &SURFACE_WOOD) != COLLIDER_NONE);
    entity_place(she(fixture), (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M + 2 });
    Input none = keys(0, 0);
    field_step(fixture, &none, 2 * SIM_HZ);
    CHECK_NEAR(she(fixture)->pos.y, MIDDLE_M, 0);
    CHECK_NEAR(she(fixture)->pos.z, rise * MIDDLE_M + 2, 1e-4);
}

/* A stone of 1.4 kg at 9 m/s, e = 0.1, from the four sides and between them: m v (1 + e) / (M + m)
 * = 0.246 m/s, gone after v - 3 ln(1 + v / 3) = 0.95 cm. Each hits at another moment of a step. */
TEST_F(Field, a_stone_nudges_her_and_she_catches_herself) {
    Input none = keys(0, 0);
    for (int32_t i = 0; i < 6; i++) {
        const float angle = 0.4f + (float)i * TAU_F / 6;
        const Vec2 way = { cosf(angle), sinf(angle) };
        sim_place_hero(&fixture->sim, (Vec2){ MIDDLE_M, MIDDLE_M });
        const float from_m = 0.6f + 9 * STEP_S * (float)i / 6;
        const Vec3 chest = { MIDDLE_M - from_m * way.x, MIDDLE_M - from_m * way.y, 1.2f };
        const Vec3 flies = { 9 * way.x, 9 * way.y, 0 };
        REQUIRE(stones_add(&fixture->sim.stones, &fixture->sim.bodies, chest, flies));
        float fastest_mps = 0;
        for (int32_t k = 0; k < SIM_HZ / 2; k++) {
            field_step(fixture, &none, 1);
            fastest_mps = fmaxf(fastest_mps, along(she(fixture)->vel, way));
        }
        const Vec3 went = vec3_sub(she(fixture)->pos, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
        CHECK_NEAR(fastest_mps, 1.4f * 9 * 1.1f / (HERO_MASS_KG + 1.4f), 0.005);
        CHECK_NEAR(vec3_len(she(fixture)->vel), 0, 0);
        CHECK_NEAR(along(went, way), 0.0095, 0.003); /* it moves her in that step too */
        CHECK_NEAR(vec3_len(went), along(went, way), 5e-4);
        CHECK_NEAR(fixture->sim.hero.heading_rad, 0, 0); /* it does not turn her */
    }
}

/* She runs into a ball of her own weight that lies there: after the blow she has (1 - e) / 2 of her
 * speed and the ball (1 + e) / 2, and what is hers goes on from there. */
TEST_F(Field, she_loses_the_momentum_she_gives) {
    Sim *sim = &fixture->sim;
    const Vec3 at = { MIDDLE_M + SLANT.x, MIDDLE_M + SLANT.y, 0.3f };
    const BodyId ball = add_ball(fixture, at, HERO_MASS_KG, (Vec3){ 0, 0, 0 });
    Input run = run_keys(SLANT.x, SLANT.y);
    she(fixture)->vel = (Vec3){ 4 * SLANT.x, 4 * SLANT.y, 0 };
    float before_mps = 0;
    for (int32_t i = 0; i < SIM_HZ && sim->bodies.vel_x[ball] == 0; i++) {
        before_mps = along(she(fixture)->vel, SLANT);
        field_step(fixture, &run, 1);
    }
    const float push_mps = (HERO_RUN_MPS - before_mps) * (1 - expf(-STEP_S / RUN_TAU_S));
    const float at_blow_mps = before_mps + push_mps;
    CHECK_NEAR(along(she(fixture)->vel, SLANT), 0.45f * at_blow_mps, 0.01);
    const float rubbed_mps = GRASS_FRICTION * GRAVITY_MPS2 * STEP_S; /* by the ground, at most */
    const float both_mps = along(ball_vel(fixture, ball), SLANT) + along(she(fixture)->vel, SLANT);
    CHECK(both_mps < at_blow_mps + 1e-3f && both_mps > at_blow_mps - rubbed_mps);
}

/* She pushes with F = mu M g while she is far from her speed. A ball of m = 100 kg that rolls on
 * the grass (c = 0.08) and rubs against her clothes (f = 0.5) feels N = F - M a of it, and
 * N (1 - f) - c (m g + f N) = 7/5 m a: together 0.50 m/s^2. */
TEST_F(Field, she_and_a_heavy_ball_push_each_other) {
    const float M = HERO_MASS_KG, m = 100, f = 0.5f, c = 0.08f;
    const float F = GRASS_FRICTION * M * GRAVITY_MPS2, share = 1 - f - c * f;
    const float theory_mps2 = (share * F - c * m * GRAVITY_MPS2) / (1.4f * m + share * M);
    const Vec3 at = { MIDDLE_M + 0.6f * SLANT.x, MIDDLE_M + 0.6f * SLANT.y, 0.35f };
    const BodyId ball = add_ball(fixture, at, m, (Vec3){ 0, 0, 0 });
    Input run = run_keys(SLANT.x, SLANT.y);
    field_step(fixture, &run, SIM_HZ / 2);
    const float from_mps = along(she(fixture)->vel, SLANT);
    field_step(fixture, &run, SIM_HZ / 4);
    const float to_mps = along(she(fixture)->vel, SLANT);
    CHECK_REL((to_mps - from_mps) * 4, theory_mps2, 0.05);
    CHECK_NEAR(to_mps, along(ball_vel(fixture, ball), SLANT), 0.02);
}

/* also one of 10 cm radius: she steps over balls of up to 7 cm */
TEST_F(Field, a_boulder_stops_her) {
    const float RADII_M[] = { 0.35f, 0.1f };
    Input run = run_keys(SLANT.x, SLANT.y);
    for (int32_t i = 0; i < 2; i++) {
        sim_place_hero(&fixture->sim, (Vec2){ MIDDLE_M, MIDDLE_M });
        const Vec3 at = { MIDDLE_M + 2 * SLANT.x, MIDDLE_M + 2 * SLANT.y, RADII_M[i] };
        const BodyId ball = add_ball(fixture, at, 1e6f, (Vec3){ 0, 0, 0 });
        float hardest_mps2 = 0;
        for (int32_t k = 0; k < 3 * SIM_HZ; k++) {
            field_step(fixture, &run, 1);
            hardest_mps2 = fmaxf(hardest_mps2, vec2_len(sim_hero_motion(&fixture->sim).accel_mps2));
        }
        CHECK_NEAR(hardest_mps2, GRAVITY_MPS2, 1e-3); /* the blow is 100 times that */
        CHECK_NEAR(vec3_len(she(fixture)->vel), 0, 0.02);
        const Vec3 apart = vec3_sub(ball_at(fixture, ball), she(fixture)->pos);
        const float touch_m = i == 0 ? HERO_RADIUS_M + 0.35f : 0.29f; /* under her round end */
        CHECK_NEAR(hypotf(apart.x, apart.y), touch_m, 0.01);
        bodies_remove(&fixture->sim.bodies, ball);
    }
}

/* stones in her way at every half metre: she kicks them away and does not stumble, whether she or
 * the stones came first into the pool (those that have not fallen asleep yet) */
TEST_F(Field, small_stones_do_not_stop_her) {
    Sim *sim = &fixture->sim;
    Input run = run_keys(1, 0);
    for (int32_t round = 0; round < 2; round++) {
        sim_place_hero(sim, (Vec2){ 20, 30 + 20 * (float)round });
        for (int32_t i = 0; i < STONES_MAX; i++) {
            const Vec3 at = { 21 + 0.5f * (float)i,
                              she(fixture)->pos.y + 0.02f * (float)(i % 7 - 3), STONE_RADIUS_M };
            REQUIRE(stones_add(&sim->stones, &sim->bodies, at, (Vec3){ 0, 0, 0 }));
        }
        if (round == 1) {
            sim_set_hero(sim, sim->hero_entity);
        }
        const float line_y = she(fixture)->pos.y;
        she(fixture)->vel.x = HERO_RUN_MPS;
        float slowest_mps = HERO_RUN_MPS, thrown_m = 0;
        for (int32_t i = 0; i < 5 * SIM_HZ; i++) {
            field_step(fixture, &run, 1);
            slowest_mps = fminf(slowest_mps, she(fixture)->vel.x);
            thrown_m = fmaxf(thrown_m, fabsf(she(fixture)->pos.y - line_y));
        }
        CHECK(slowest_mps > 0.98f * HERO_RUN_MPS);
        CHECK(thrown_m < 1e-3f);
        CHECK(ball_at(fixture, sim->stones.ids[0]).x > 22);
    }
}

/* rolled over by half a ton, with a wall behind her */
TEST_F(Field, nothing_pushes_her_into_a_wall) {
    Shape wall = shape_wall((Vec3){ MIDDLE_M + 0.6f, MIDDLE_M, 0 }, (Vec2){ 0.1f, 5 }, 3);
    REQUIRE(colliders_add(&fixture->sim.colliders, &wall, &SURFACE_WOOD) != COLLIDER_NONE);
    add_ball(fixture, (Vec3){ MIDDLE_M - 3, MIDDLE_M + 0.05f, 0.4f }, 500, (Vec3){ 8, 0, 0 });
    Input none = keys(0, 0);
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        field_step(fixture, &none, 1);
        const Vec3 at = she(fixture)->pos;
        CHECK(shape_footprint_gap(&wall, (Vec2){ at.x, at.y }).gap_m > HERO_RADIUS_M - 2e-3f);
        CHECK_NEAR(at.z, 0, 0);
    }
}

TEST_F(Field, hero_put_elsewhere_stands_still_and_keeps_facing) {
    Input north = run_keys(0, 1);
    field_step(fixture, &north, 3 * SIM_HZ);
    sim_place_hero(&fixture->sim, (Vec2){ 20, 20 });
    const HeroMotion m = sim_hero_motion(&fixture->sim);
    CHECK_NEAR(vec3_len(m.vel) + vec2_len(m.accel_mps2) + fabsf(m.turn_radps), 0, 0);
    CHECK_NEAR(m.heading_rad, PI_F / 2, 0.01);
    field_step(fixture, &north, SIM_HZ);
    CHECK(she(fixture)->vel.y < HERO_RUN_MPS);
}

/* so far backwards, still facing the same way; with the run key held no faster */
TEST_F(Walker, step_asked_of_her_is_so_long_and_does_not_turn_her) {
    static const float LONG_M[] = { 0.25f, 0.6f };
    for (int32_t i = 0; i < 2; i++) {
        const float from = fixture->body.pos.x;
        Input none = run_keys(0, 0);
        hero_take_step(&fixture->hero, (Vec2){ -LONG_M[i], 0 }, HERO_WALK_MPS);
        for (int32_t k = 0; k < SIM_HZ; k++) {
            step(fixture, &none, 1);
            CHECK(speed(fixture) <= HERO_WALK_MPS);
        }
        CHECK_NEAR(from - fixture->body.pos.x, LONG_M[i], 0.02);
        CHECK_NEAR(fixture->hero.facing_rad, 0, 0);
        CHECK_NEAR(speed(fixture), 0, 0);
    }
}

/* also while she still goes the other way: with the push of her feet, not only their friction */
TEST_F(Walker, step_back_asked_of_a_runner_brakes_her) {
    Input east = run_keys(1, 0), none = keys(0, 0);
    step(fixture, &east, SIM_HZ);
    const float coast_m = hero_coast_m(fixture->body.vel.x);
    const float from = fixture->body.pos.x;
    float furthest = from;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        hero_take_step(&fixture->hero, (Vec2){ -0.05f, 0 }, HERO_WALK_MPS);
        step(fixture, &none, 1);
        furthest = fmaxf(furthest, fixture->body.pos.x);
    }
    CHECK(furthest - from < 0.95f * coast_m);
    CHECK_NEAR(fixture->hero.facing_rad, 0, 0);
}

TEST_F(Walker, key_goes_before_a_step_asked_of_her) {
    Input north = keys(0, 1);
    hero_take_step(&fixture->hero, (Vec2){ -0.6f, 0 }, HERO_WALK_MPS);
    step(fixture, &north, 30);
    CHECK_NEAR(fixture->body.pos.x, MIDDLE_M, 0);
    CHECK_NEAR(fixture->hero.facing_rad, PI_F / 2, 1e-5);
}

/* every field that a later step reads */
TEST(hero_hash_sees_every_part_of_her) {
    Hero hero;
    hero_init(&hero);
    float *const parts[] = { &hero.pace.walk_mps, &hero.pace.run_mps, &hero.pace.sprint_mps,
                             &hero.run_again_s,   &hero.key.x,        &hero.key.y,
                             &hero.step_to.x,     &hero.step_to.y,    &hero.step_m,
                             &hero.walked_m,      &hero.bow_to.x,     &hero.bow_to.y,
                             &hero.vel_mps.x,     &hero.vel_mps.y,    &hero.accel_mps2.x,
                             &hero.accel_mps2.y,  &hero.facing_rad,   &hero.heading_rad,
                             &hero.turn_radps,    &hero.wants_mps.x,  &hero.wants_mps.y,
                             &hero.strives.x,     &hero.strives.y };
    uint32_t hash = hero_hash(&hero);
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
        *parts[i] += 1;
        CHECK(hero_hash(&hero) != hash);
        hash = hero_hash(&hero);
    }
    hero.sprints = true;
    CHECK(hero_hash(&hero) != hash);
    hash = hero_hash(&hero);
    hero.bows = true;
    CHECK(hero_hash(&hero) != hash);
    hash = hero_hash(&hero);
    hero.faces_on = true;
    CHECK(hero_hash(&hero) != hash);
}

static bool walker_setup(Walker *w) {
    w->props = SURFACE_SHORT_GRASS;
    w->body = (Entity){ .pos = { MIDDLE_M, MIDDLE_M, 0 },
                        .radius_m = HERO_RADIUS_M,
                        .height_m = HERO_HEIGHT_M,
                        .grounded = true };
    w->dt_s = SIM_DT_S;
    hero_init(&w->hero);
    return terrain_init(&w->terrain, POSTS, POSTS) && colliders_init(&w->colliders, 1);
}

static void walker_teardown(Walker *w) {
    colliders_shutdown(&w->colliders);
    terrain_shutdown(&w->terrain);
}

static bool field_setup(Field *f) {
    if (!sim_init(&f->sim, &(SimConfig){ .seed = 1 })) {
        return false;
    }
    sim_set_hero(&f->sim, world_add_entity(&f->sim.world, (Vec3){ MIDDLE_M, MIDDLE_M, 0 },
                                           HERO_RADIUS_M, HERO_HEIGHT_M));
    Input none = keys(0, 0);
    field_step(f, &none, 1);
    return true;
}

static void field_teardown(Field *f) {
    sim_shutdown(&f->sim);
}

static void tilt(Terrain *t, float rise) {
    for (int32_t i = 0; i < t->posts_x * t->posts_y; i++) {
        t->height[i] = rise * (float)(i / t->posts_x);
    }
    terrain_update_height_bounds(t);
}

static float slope_of(float degrees) {
    return tanf(degrees * PI_F / 180);
}

static Input keys(float east, float north) {
    Input in = input_neutral();
    in.move = (Vec2){ east, north };
    return in;
}

static Input run_keys(float east, float north) {
    Input in = keys(east, north);
    in.held[ACT_RUN] = true;
    return in;
}

/* what sim_step does with her, on ground and with steps of the test's choice */
static void step(Walker *w, const Input *in, int32_t steps) {
    const SurfaceQuery surface = surface_uniform(&w->props);
    for (int32_t i = 0; i < steps; i++) {
        hero_step_control(&w->hero, &w->body, in,
                          &(HeroFooting){ &w->terrain, &surface, w->dt_s, 0, &w->colliders, 0, 0 });
        entity_step(&w->body, &(EntitySurroundings){ &w->terrain, &w->colliders }, w->dt_s);
        hero_note_motion(&w->hero, &w->body, w->dt_s);
    }
}

static float speed(const Walker *w) {
    return hypotf(w->body.vel.x, w->body.vel.y);
}

/* until she has reached it from below or from above, 30 s at most */
static float seconds_until_speed(Walker *w, const Input *in, float mps) {
    const bool rises = speed(w) < mps;
    int32_t steps = 0;
    while (steps < 30 * SIM_HZ && (rises ? speed(w) < mps : speed(w) > mps)) {
        step(w, in, 1);
        steps++;
    }
    return (float)steps * w->dt_s;
}

/* on her way east at that speed the key goes west */
static Bow turn_about(Walker *w, float mps) {
    entity_place(&w->body, (Vec3){ MIDDLE_M, MIDDLE_M, 0 });
    hero_stand_still(&w->hero);
    w->body.vel.x = mps;
    Input west = mps > HERO_WALK_MPS ? run_keys(-1, 0) : keys(-1, 0);
    Bow bow = { 0, mps };
    for (int32_t i = 0; i < 5 * SIM_HZ; i++) {
        step(w, &west, 1);
        bow.slowest_mps = fminf(bow.slowest_mps, speed(w));
    }
    bow.width_m = w->body.pos.y - MIDDLE_M;
    return bow;
}

static float settled_speed(float rise, bool uphill, bool runs) {
    Walker w = { 0 };
    if (!CHECK(walker_setup(&w))) {
        return 0;
    }
    tilt(&w.terrain, rise);
    entity_place(&w.body, (Vec3){ MIDDLE_M, MIDDLE_M, rise * MIDDLE_M });
    Input in = keys(0, uphill ? 1 : -1);
    in.held[ACT_RUN] = runs;
    step(&w, &in, LONG_STEPS);
    const float mps = speed(&w);
    walker_teardown(&w);
    return mps;
}

static Entity *she(Field *f) {
    return &f->sim.world.ents[f->sim.hero_entity];
}

static float along(Vec3 v, Vec2 way) {
    return v.x * way.x + v.y * way.y;
}

static Vec3 ball_at(const Field *f, BodyId ball) {
    return bodies_pos_at(&f->sim.bodies, ball, 1);
}

static Vec3 ball_vel(const Field *f, BodyId ball) {
    const Bodies *b = &f->sim.bodies;
    return (Vec3){ b->vel_x[ball], b->vel_y[ball], b->vel_z[ball] };
}

static void field_step(Field *f, const Input *in, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        sim_step(&f->sim, in);
    }
}

static BodyId add_ball(Field *f, Vec3 at, float mass_kg, Vec3 vel_mps) {
    BodySpawn ball = body_spawn_sphere(at, at.z, mass_kg);
    ball.vel_mps = vel_mps;
    return bodies_add(&f->sim.bodies, &ball);
}
