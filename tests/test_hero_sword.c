/* Her sword against what fencers and rulers say: how long it is, how fast its tip gets, which part
 * of her turns first, and that nothing leaps whatever keys are pressed. Played through the sim, so
 * her legs and the mover are the real ones. */
#include "check.h"

#include "clock.h"
#include "hero_sword_fixture.h"
#include "hero_sword_place.h"
#include "rng.h"
#include "sim.h"

#define FAST_MPS 15.0f /* the tip of a trained cut: 17 to 25, Kanzaki and Ito 2004 */
#define FASTEST_MPS 25.0f

typedef struct { /* one cut from its first step to its last */
    float peak_mps, first_mps, last_mps;
    int32_t hips_at, chest_at, blade_at; /* the steps in which each turned fastest */
    int32_t steps;
} Cut;

static void tap(Fencer *f, Vec2 way);
static Cut watch_cut(Fencer *f);
static void check_cut(const Cut *cut);
static float turned(const BodyAxes *before, const BodyAxes *now);

FIXTURE(Fencer, fencer_setup, fencer_teardown)

/* one key: from the sheath the draw and its cut, then the falling and the rising cut in turns */
TEST_F(Fencer, attack_key_gives_the_next_cut_each_time) {
    static const SwordMoveId ORDER[] = { MOVE_DRAW_CUT, MOVE_FALLING_CUT, MOVE_RISING_CUT,
                                         MOVE_FALLING_CUT };
    for (int32_t i = 0; i < 4; i++) {
        press(fixture, ACT_ATTACK);
        REQUIRE(come_to(fixture, ORDER[i]));
        wait_steps(fixture, SIM_HZ / 2);
    }
    wait_steps(fixture, 2 * SIM_HZ);
    CHECK_INT(sword_of(fixture)->move, MOVE_GUARD); /* the blade stays out */
}

TEST_F(Fencer, runner_cuts_without_slowing_down) {
    walk(fixture, true);
    wait_steps(fixture, 2 * SIM_HZ);
    press(fixture, ACT_ATTACK);
    REQUIRE(come_to(fixture, MOVE_CARRY));
    const float before_mps = fixture->sim.world.ents[0].vel.x;
    press(fixture, ACT_ATTACK);
    CHECK_INT(sword_of(fixture)->move, MOVE_RUNNING_CUT);
    int32_t steps = 0;
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        const Foot *foot = fixture->sim.gait.foot;
        const bool was_down[] = { foot[SIDE_LEFT].planted, foot[SIDE_RIGHT].planted };
        step(fixture);
        steps += !was_down[SIDE_LEFT] && foot[SIDE_LEFT].planted;
        steps += !was_down[SIDE_RIGHT] && foot[SIDE_RIGHT].planted;
        CHECK(fixture->sim.world.ents[0].vel.x > before_mps - 0.01f);
    }
    CHECK(steps >= 1);
}

/* the tip starts from rest, gets as fast as that of a trained fencer and comes to rest */
TEST_F(Fencer, tip_of_every_cut_peaks_between_15_and_25_mps) {
    static const SwordMoveId CUTS[] = { MOVE_DRAW_CUT, MOVE_FALLING_CUT, MOVE_RISING_CUT };
    for (int32_t i = 0; i < 3; i++) {
        press(fixture, ACT_ATTACK);
        REQUIRE(come_to(fixture, CUTS[i]));
        const Cut cut = watch_cut(fixture);
        check_cut(&cut);
        CHECK_NEAR(sword_of(fixture)->best_tip_mps, cut.peak_mps, 1); /* and her step into it */
    }
}

TEST_F(Fencer, tip_of_a_runners_cut_is_as_fast_against_her) {
    walk(fixture, true);
    wait_steps(fixture, 2 * SIM_HZ);
    press(fixture, ACT_ATTACK);
    REQUIRE(come_to(fixture, MOVE_CARRY));
    press(fixture, ACT_ATTACK);
    const Cut cut = watch_cut(fixture);
    check_cut(&cut);
}

/* HERO-09 cuts with what lies between two steps, so nothing may be missing and nothing bend */
TEST_F(Fencer, blade_keeps_its_length_and_each_sweep_begins_where_the_last_ended) {
    Rng rng;
    rng_seed(&rng, 11);
    SwordSweep last = sword_of(fixture)->sweep;
    float off_m = 0, gap_m = 0, edge_off = 0;
    for (int32_t i = 0; i < PLAY_STEPS; i++) {
        press_at_random(fixture, &rng);
        step(fixture);
        const SwordSweep *s = &sword_of(fixture)->sweep;
        off_m = fmaxf(off_m, fabsf(vec3_len(vec3_sub(s->tip, s->base)) - BLADE_M));
        gap_m = fmaxf(gap_m, vec3_len(vec3_sub(s->prev_tip, last.tip)));
        gap_m = fmaxf(gap_m, vec3_len(vec3_sub(s->prev_base, last.base)));
        edge_off = fmaxf(edge_off, fabsf(vec3_dot(s->edge, vec3_sub(s->tip, s->base))));
        edge_off = fmaxf(edge_off, fabsf(vec3_len(s->edge) - 1));
        last = *s;
    }
    CHECK(off_m < 1e-4f);
    CHECK(gap_m == 0);
    CHECK(edge_off < 1e-4f);
}

/* the edge leads: a cut with the flat or the back is none */
TEST_F(Fencer, edge_goes_first_in_every_cut) {
    for (int32_t i = 0; i < 4; i++) {
        press(fixture, ACT_ATTACK);
        for (int32_t k = 0; k < SIM_HZ; k++) {
            step(fixture);
            const SwordSweep *s = &sword_of(fixture)->sweep;
            const Vec3 way = vec3_sub(s->tip, s->prev_tip);
            if (s->cutting && s->tip_mps > FAST_MPS) {
                CHECK(vec3_dot(vec3_norm(way), s->edge) > 0.9f);
            }
        }
    }
}

/* two seconds from any moment on, whatever she was doing */
TEST_F(Fencer, sheathe_key_puts_it_away_within_two_seconds_of_any_moment) {
    for (int32_t moment = 1; moment < 2 * SIM_HZ; moment += 7) {
        press(fixture, ACT_ATTACK);
        wait_steps(fixture, SIM_HZ / 3);
        press(fixture, ACT_ATTACK);
        wait_steps(fixture, moment);
        press(fixture, ACT_SHEATHE);
        wait_steps(fixture, 2 * SIM_HZ - 1);
        CHECK_INT(sword_of(fixture)->move, MOVE_SHEATHED);
        const Sheath sheath = hero_sheath_at(sword_of(fixture), 1);
        CHECK_NEAR(vec3_len(vec3_sub(sword_of(fixture)->sweep.base, sheath.mouth)), 0, 0.01);
        CHECK(vec3_dot(sword_of(fixture)->axes.fwd, sheath.to_tip) > 0.9999f);
    }
}

/* 5 cm are 2 characters at the default zoom. In the sheath the tip is hidden: her hand shows it. */
TEST_F(Fencer, press_shows_in_the_very_step) {
    static const Action KEYS[] = { ACT_ATTACK, ACT_ATTACK, ACT_ATTACK, ACT_SHEATHE };
    for (int32_t i = 0; i < 4; i++) {
        press(fixture, KEYS[i]);
        const SwordSweep *s = &sword_of(fixture)->sweep;
        const Skeleton *body = &fixture->sim.gait.body;
        const int32_t hand = JOINT_HAND + SIDE_RIGHT;
        const float tip_m = vec3_len(vec3_sub(s->tip, s->prev_tip));
        const float hand_m = vec3_len(vec3_sub(body->joint[hand], body->prev[hand]));
        CHECK((i == 0 ? hand_m : tip_m) > 0.05f);
        wait_steps(fixture, 2 * SIM_HZ);
    }
}

/* Keys at any moment, on the move or not: outside of a cut no joint is faster than 14 m/s, 23 cm in
 * a step, and the tip not faster than in one. */
TEST_F(Fencer, nothing_leaps_between_the_moves) {
    Rng rng;
    rng_seed(&rng, 3);
    float joint_mps = 0, tip_mps = 0;
    for (int32_t i = 0; i < PLAY_STEPS; i++) {
        const Place her = { fixture->sim.world.ents[0].pos, fixture->sim.gait.heading_rad };
        press_at_random(fixture, &rng);
        step(fixture);
        const SwordSweep *s = &sword_of(fixture)->sweep;
        if (!s->cutting) {
            joint_mps = fmaxf(joint_mps, fastest_joint_mps(fixture, &her));
            tip_mps = fmaxf(tip_mps, own_mps(fixture, &her, s->prev_tip, s->tip));
        }
    }
    CHECK(joint_mps < 14);
    CHECK(tip_mps < FASTEST_MPS);
}

/* attack and sheathe in turns, one a step: each sets the sword off for a new place, and their
 * speeds do not add up */
TEST_F(Fencer, keys_in_quick_turns_do_not_whip_the_sword) {
    for (int32_t moment = 0; moment < SIM_HZ / 2; moment++) {
        press(fixture, ACT_ATTACK);
        wait_steps(fixture, 2 * SIM_HZ);
        press(fixture, ACT_ATTACK);
        wait_steps(fixture, moment);
        float tip_mps = 0;
        for (int32_t i = 0; i < 8; i++) {
            press(fixture, i % 2 == 0 ? ACT_SHEATHE : ACT_ATTACK);
            const SwordSweep *s = &sword_of(fixture)->sweep;
            tip_mps = s->cutting ? tip_mps : fmaxf(tip_mps, s->tip_mps);
        }
        CHECK(tip_mps < FASTEST_MPS);
    }
}

/* the whole sword on its way without turning, and turning about its middle */
TEST(sword_energy_is_that_of_a_moving_and_a_turning_sword) {
    const Vec3 way = { 3, 0, 4 };
    CHECK_REL(sword_energy_j(way, way), 0.5f * SWORD_MASS_KG * 25, 1e-4);
    /* 10 rad/s about the centre of mass: it stays, so only the turning counts */
    const Vec3 base = { 0, -10 * SWORD_BALANCE_M, 0 };
    const Vec3 tip = { 0, 10 * (BLADE_M - SWORD_BALANCE_M), 0 };
    const float inertia = SWORD_MASS_KG * 1.02f * 1.02f / 12; /* an even rod as long */
    CHECK_REL(sword_energy_j(base, tip), 0.5f * inertia * 100, 1e-3);
}

/* about 1 kg at the speeds of a cut: tens of joules */
TEST_F(Fencer, fast_cut_carries_tens_of_joules) {
    press(fixture, ACT_ATTACK);
    float most_j = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
        most_j = fmaxf(most_j, sword_of(fixture)->sweep.energy_j);
    }
    CHECK(most_j > 30 && most_j < 120);
}

TEST_F(Fencer, script_of_keys_ends_in_the_golden_state) {
    Rng rng;
    rng_seed(&rng, 8);
    for (int32_t i = 0; i < 20 * SIM_HZ; i++) {
        press_at_random(fixture, &rng);
        step(fixture);
    }
    CHECK_GOLDEN("sword_after_20_s", hero_sword_hash(sword_of(fixture)));
}

/* no sweep from the old place to the new one, and nothing of the cut goes on */
TEST_F(Fencer, sword_is_in_its_sheath_after_she_was_put_elsewhere) {
    press(fixture, ACT_ATTACK);
    REQUIRE(come_to(fixture, MOVE_DRAW_CUT));
    wait_steps(fixture, SIM_HZ / 8);
    sim_place_hero(&fixture->sim, (Vec2){ START_M + 40, START_M - 25 });
    step(fixture);
    const SwordSweep *s = &sword_of(fixture)->sweep;
    CHECK_INT(sword_of(fixture)->move, MOVE_SHEATHED);
    CHECK(!s->cutting);
    CHECK(vec3_len(vec3_sub(s->tip, s->prev_tip)) < 0.01f);
}

TEST_F(Fencer, pressed_key_that_waits_is_in_the_hash) {
    const uint32_t before = hero_sword_hash(sword_of(fixture));
    fixture->sim.sword.wish = WISH_CUT;
    CHECK(hero_sword_hash(sword_of(fixture)) != before);
}

/* half a pace, whatever key is held */
TEST_F(Fencer, step_into_a_cut_is_as_long_with_the_run_key_held) {
    fixture->in.held[ACT_RUN] = true;
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, SIM_HZ);
    const float step_m = fixture->sim.world.ents[0].pos.x - START_M;
    CHECK(step_m > 0.1f && step_m < 0.35f);
}

/* A tap is a step of its own, begun or not when the key of the cut goes down: both together are one
 * step, and she sets off only once. */
TEST_F(Fencer, tap_ahead_and_the_step_into_a_cut_are_one_step) {
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, 3);
    tap(fixture, (Vec2){ 1, 0 });
    const Entity *her = &fixture->sim.world.ents[0];
    bool slows = false;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        const float before_mps = her->vel.x;
        step(fixture);
        CHECK(!slows || her->vel.x <= before_mps);
        slows = her->vel.x < before_mps;
    }
    CHECK(her->pos.x - START_M > 0.2f && her->pos.x - START_M < 0.35f);
}

TEST_F(Fencer, tap_behind_her_turns_her_on_the_spot_in_a_cut) {
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, 3);
    tap(fixture, (Vec2){ -1, 0 });
    wait_steps(fixture, SIM_HZ);
    CHECK_NEAR(cosf(fixture->sim.gait.heading_rad), -1, 0.01);
    CHECK_NEAR(fixture->sim.world.ents[0].pos.x, START_M, 0.05);
}

TEST_F(Fencer, no_step_into_a_cut_without_ground_under_her) {
    press(fixture, ACT_JUMP);
    wait_steps(fixture, 3);
    REQUIRE(!fixture->sim.world.ents[0].grounded);
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, 5);
    CHECK_NEAR(fixture->sim.world.ents[0].pos.x, START_M, 0.001);
}

/* whoever is cut asks only for `cutting`: the back of the blade cuts nothing */
TEST_F(Fencer, steel_cuts_only_while_its_edge_goes_first) {
    Rng rng;
    rng_seed(&rng, 33);
    int32_t cutting = 0, backwards = 0;
    for (int32_t i = 0; i < PLAY_STEPS; i++) {
        press_at_random(fixture, &rng);
        step(fixture);
        const SwordSweep *s = &sword_of(fixture)->sweep;
        cutting += s->cutting;
        backwards += s->cutting && vec3_dot(vec3_sub(s->tip, s->prev_tip), s->edge) <= 0;
    }
    CHECK(cutting > PLAY_STEPS / 10);
    CHECK_INT(backwards, 0);
}

/* the way up is as steep as grass grows on: 17 degrees */
TEST_F(Fencer, tip_stays_out_of_the_ground_uphill) {
    Terrain *terrain = &fixture->sim.terrain;
    for (int32_t i = 0; i < terrain->posts_x * terrain->posts_y; i++) {
        terrain->height[i] = 0.3f * (float)(i % terrain->posts_x);
    }
    terrain_update_height_bounds(terrain);
    Rng rng;
    rng_seed(&rng, 5);
    float deepest_m = 0;
    for (int32_t i = 0; i < PLAY_STEPS; i++) {
        if (i % (10 * SIM_HZ) == 0) { /* or she leaves the map */
            sim_place_hero(&fixture->sim, (Vec2){ START_M, START_M });
            fixture->sim.outfit = (HeroCloth){ 0 };
        }
        press_at_random(fixture, &rng);
        step(fixture);
        const Vec3 tip = sword_of(fixture)->sweep.tip;
        deepest_m = fmaxf(deepest_m, terrain_height(terrain, tip.x, tip.y) - tip.z);
    }
    CHECK(deepest_m < 0.01f);
}

TEST_F(Fencer, peak_on_the_panel_is_that_of_the_last_cut) {
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, 2 * SIM_HZ);
    fixture->sim.sword.best_tip_mps = 99;
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, SIM_HZ);
    CHECK(sword_of(fixture)->best_tip_mps > FAST_MPS && sword_of(fixture)->best_tip_mps < 30);
}

static void tap(Fencer *f, Vec2 way) {
    f->in.move = way;
    wait_steps(f, 5);
    f->in.move = (Vec2){ 0, 0 };
}

/* against her own speed; ends with the first step that is no longer in the cut */
static Cut watch_cut(Fencer *f) {
    Cut cut = { 0 };
    float hips = 0, chest = 0, blade = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        const BodyAxes pelvis_was = f->sim.gait.body.pelvis, chest_was = f->sim.gait.body.chest;
        const HeroSword *sword = &f->sim.sword;
        step(f);
        const SwordMove *move = &SWORD_MOVES[sword->move];
        const bool cuts = move->cut_key > 0 && sword->time_s > move->keys[move->cut_key - 1].at_s &&
                          sword->time_s < move->keys[move->cut_key].at_s + SIM_DT_S;
        if (!cuts) {
            if (cut.steps > 0) {
                break;
            }
            continue;
        }
        const Vec3 way = vec3_sub(sword->sweep.tip, sword->sweep.prev_tip);
        const Vec3 vel = f->sim.world.ents[0].vel;
        const float mps = vec3_len(vec3_sub(vec3_scale(way, SIM_HZ), vel));
        cut.first_mps = cut.steps == 0 ? mps : cut.first_mps;
        cut.last_mps = mps;
        cut.peak_mps = fmaxf(cut.peak_mps, mps);
        const float turns[] = { turned(&pelvis_was, &f->sim.gait.body.pelvis),
                                turned(&chest_was, &f->sim.gait.body.chest),
                                turned(&sword->prev_axes, &sword->axes) };
        cut.hips_at = turns[0] > hips ? i : cut.hips_at;
        cut.chest_at = turns[1] > chest ? i : cut.chest_at;
        cut.blade_at = turns[2] > blade ? i : cut.blade_at;
        hips = fmaxf(hips, turns[0]);
        chest = fmaxf(chest, turns[1]);
        blade = fmaxf(blade, turns[2]);
        cut.steps++;
    }
    return cut;
}

/* the hips lead the shoulders and those the wrists by about 30 ms each, 2 steps */
static void check_cut(const Cut *cut) {
    CHECK(cut->steps > 10);
    CHECK(cut->peak_mps > FAST_MPS && cut->peak_mps < FASTEST_MPS);
    CHECK(cut->first_mps < 0.35f * cut->peak_mps);
    CHECK(cut->last_mps < 0.1f * cut->peak_mps);
    CHECK(cut->chest_at - cut->hips_at >= 1 && cut->chest_at - cut->hips_at <= 4);
    CHECK(cut->blade_at - cut->chest_at >= 1 && cut->blade_at - cut->chest_at <= 4);
}

static float turned(const BodyAxes *before, const BodyAxes *now) {
    return vec3_len(vec3_sub(now->fwd, before->fwd));
}

/* a cut learnt from a clip: here one that only lifts the blade upright and lets it down ahead */
TEST_F(Fencer, learnt_cut_puts_the_sword_and_her_breast_where_the_clip_has_them) {
    static SwordMove moves[MOVE_COUNT];
    static SwordMoment moment[2 * SIM_HZ];
    memcpy(moves, SWORD_MOVES, sizeof moves);
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        const float blade_rad = 0.5f * PI_F * (1 - clampf((float)i * MOMENT_S / 0.4f, 0, 1));
        const SwordPlace place = { 0.5f * PI_F, 0.2f, 0.45f, blade_rad };
        moment[i] = (SwordMoment){ hero_sword_free_hold(place), 0.1f, 0.3f, 0.2f };
    }
    moves[MOVE_FALLING_CUT].moment = moment;
    moves[MOVE_FALLING_CUT].moments = 2 * SIM_HZ;
    fixture->sim.sword.moves = moves;
    press(fixture, ACT_ATTACK);
    REQUIRE(come_to(fixture, MOVE_GUARD));
    press(fixture, ACT_ATTACK);
    REQUIRE(come_to(fixture, MOVE_FALLING_CUT));
    const HeroSword *sword = sword_of(fixture);
    while (sword->time_s < 0.5f) {
        step(fixture);
    }
    CHECK_NEAR(sword->channel[SWORD_CHEST], 0.3f, 1e-4f);
    CHECK_NEAR(vec3_dot(sword->held.axes.fwd, (Vec3){ 1, 0, 0 }), 1, 1e-3f);
    CHECK(sword->best_tip_mps > 1);
}
