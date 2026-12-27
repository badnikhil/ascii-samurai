/* how the hero gets her speed: starting, stopping, curves, slopes, sliding, and what a stone does
 * to her. The expected numbers are worked out from the forces: a gap d between the speed she has
 * and the one she wants closes evenly at mu g while that is less than d / tau, then as exp(-t /
 * tau). */
#include <math.h>

#include "check.h"

#include "clock.h"
#include "hero.h"
#include "hero_about.h"
#include "hero_fixture.h"
#include "physics_constants.h"

#define WALK_TAU_S 0.25f

typedef struct {
    float width_m, slowest_mps;
} Bow;

static Bow turn_about(Walker *w, float mps);

FIXTURE(Walker, walker_setup, walker_teardown)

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

TEST(turn_about_takes_the_time_asked_for_and_a_small_one_none_more) {
    const HeroPace pace = { HERO_WALK_MPS, HERO_RUN_MPS, HERO_SPRINT_MPS, 0.55f };
    const float dt_s = 1 / 60.0f;
    Hero hero;
    hero_init(&hero);
    hero.pace = pace;
    const Vec2 small = { cosf(1.0f), sinf(1.0f) };
    CHECK(vec2_len(vec2_sub(hero_about_steer(&hero, (Vec2){ 1, 0 }, small), small)) < 1e-6f);
    CHECK(!hero_about_turn(&hero, small, dt_s));
    const Vec2 back = { -1, 0 };
    CHECK(vec2_len(hero_about_steer(&hero, (Vec2){ 1, 0 }, back)) < 0.1f);
    float took_s = 0, last_rad = 0;
    while (fabsf(remainderf(hero.heading_rad - PI_F, TAU_F)) > 0.4f && took_s < 2) {
        hero_about_steer(&hero, (Vec2){ 0, 0 }, back);
        CHECK(hero_about_turn(&hero, back, dt_s));
        CHECK(fabsf(hero.heading_rad) >= fabsf(last_rad));
        last_rad = hero.heading_rad;
        took_s += dt_s;
    }
    CHECK(took_s > 0.45f && took_s < 0.6f);
}
