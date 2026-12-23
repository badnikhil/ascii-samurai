/* Her cuts into solid things, played through the sim: where the blade stops, for how long, what her
 * arms do and that her legs stay hers. */
#include "check.h"

#include <string.h>

#include "clock.h"
#include "rng.h"
#include "sim.h"

#define MAP_POSTS 256
#define TIP_FROM_HER_M 1.3f
#define START_M 128.0f
#define LONGEST_STUCK_S 0.4f
#define DRAW_CUT_IN_STEPS 25 /* from the key to the moment after the blade has met the post */
#define RUN_MPS 7
#define PLAY_STEPS test_share(2 * 60 * SIM_HZ)

typedef struct {
    Sim sim, twin; /* the twin has nothing in her way */
    Input in;
} Fencer;

static bool fencer_setup(Fencer *fixture);
static void fencer_teardown(Fencer *fixture);
static bool start_sim(Sim *sim);
static void add_post(Sim *sim, float radius_m, const SurfaceProps *surface);
static void begin_again(Sim *sim);
static void step(Fencer *f);
static void cut(Fencer *f);
static bool come_to_strike(Fencer *f, StrikeKind kind);
static float tip_off_m(const Fencer *f);

FIXTURE(Fencer, fencer_setup, fencer_teardown)

static const HeroSword *sword_of(const Fencer *f) {
    return &f->sim.sword;
}

TEST_F(Fencer, thick_post_holds_the_blade_and_she_pulls_it_free) {
    add_post(&fixture->sim, 0.08f, &SURFACE_WOOD);
    cut(fixture);
    REQUIRE(come_to_strike(fixture, STRIKE_STUCK));
    const Vec3 at = sword_of(fixture)->sweep.tip, edge = sword_of(fixture)->sweep.edge;
    Vec3 pulled = { 0, 0, 0 };
    int32_t still = 0, stuck = 0;
    while (sword_of(fixture)->stuck_s > 0 && stuck < SIM_HZ) {
        step(fixture);
        if (sword_of(fixture)->stuck_s > 0) {
            pulled = vec3_sub(sword_of(fixture)->sweep.tip, at);
            still += vec3_len(pulled) == 0;
        }
        stuck++;
    }
    CHECK(still > SIM_HZ / 5);
    CHECK((float)stuck <= LONGEST_STUCK_S * SIM_HZ + 1);
    /* out of the kerf the way it went in */
    CHECK(vec3_dot(pulled, edge) < -0.04f);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    CHECK_INT(sword_of(fixture)->move, MOVE_GUARD);
}

/* the keys to walk away count at once, and the blade comes with her */
TEST_F(Fencer, stuck_blade_never_keeps_her_from_walking_away) {
    add_post(&fixture->sim, 0.08f, &SURFACE_WOOD);
    /* the twin steps the same way before a stump that the blade passes over */
    const Shape stump = shape_post((Vec3){ START_M + 1, START_M, 0 }, 0.08f, 0.6f);
    colliders_add(&fixture->twin.colliders, &stump, &SURFACE_WOOD);
    cut(fixture);
    REQUIRE(come_to_strike(fixture, STRIKE_STUCK));
    fixture->in.move = (Vec2){ -1, 0 };
    fixture->in.held[ACT_RUN] = true;
    float behind_m = 0;
    int32_t stuck = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
        stuck += sword_of(fixture)->stuck_s > 0;
        behind_m = fmaxf(
            behind_m, fabsf(fixture->sim.world.ents[0].pos.x - fixture->twin.world.ents[0].pos.x));
    }
    CHECK(stuck < SIM_HZ / 6); /* she does not wait until it is pulled free */
    CHECK(behind_m < 0.01f);
    CHECK(tip_off_m(fixture) < 2);
}

/* the key of the next cut waits while the blade is held, and counts as it comes free */
TEST_F(Fencer, cut_pressed_while_the_blade_is_stuck_follows) {
    add_post(&fixture->sim, 0.08f, &SURFACE_WOOD);
    cut(fixture);
    REQUIRE(come_to_strike(fixture, STRIKE_STUCK));
    cut(fixture);
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        step(fixture);
    }
    /* the one that begins nearer to where the blade was stopped, on her left */
    CHECK_INT(sword_of(fixture)->move, MOVE_RISING_CUT);
}

/* stone gives half of the speed back: the blade swings back round her hands, which hardly move, and
 * has no more energy than the blow left it */
TEST_F(Fencer, stone_throws_the_blade_back) {
    add_post(&fixture->sim, 0.2f, &SURFACE_STONE);
    cut(fixture);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture); /* from above */
    REQUIRE(come_to_strike(fixture, STRIKE_THROWN));
    const BladeStrike strike = sword_of(fixture)->last_strike;
    const SwordSweep at = sword_of(fixture)->sweep;
    step(fixture);
    const SwordSweep *now = &sword_of(fixture)->sweep;
    const Vec3 hilt_mps = vec3_scale(vec3_sub(now->base, at.base), SIM_HZ);
    const Vec3 tip_mps = vec3_scale(vec3_sub(now->tip, at.tip), SIM_HZ);
    const Vec3 swings = vec3_sub(tip_mps, hilt_mps);
    const Vec3 should = vec3_sub(strike.vel_tip, strike.vel_base);
    CHECK(vec3_dot(vec3_norm(swings), vec3_norm(should)) > 0.8f);
    CHECK(vec3_len(swings) > 0.5f * vec3_len(should));
    CHECK(vec3_len(hilt_mps) < 3); /* it came with 7 */
    CHECK(now->energy_j < at.energy_j - strike.energy_j);
    CHECK_INT(sword_of(fixture)->move, MOVE_GUARD);
    CHECK_INT(now->cutting, false);
}

/* in no step of a blow does the steel lie deeper in stone than its own back is high */
TEST_F(Fencer, blade_does_not_pass_through_stone_in_a_blow) {
    add_post(&fixture->sim, 0.2f, &SURFACE_STONE);
    const Shape *post = &colliders_get(&fixture->sim.colliders, 0)->shape;
    float deepest_m = 0;
    int32_t cutting = 0;
    for (int32_t i = 0; i < 10 * SIM_HZ; i++) {
        fixture->in.pressed[ACT_ATTACK] = i % 45 == 0;
        const bool was_out = i > 0 && shape_gap(post, sword_of(fixture)->sweep.tip).gap_m > 0;
        step(fixture);
        const SwordSweep *s = &sword_of(fixture)->sweep;
        for (int32_t k = 0; k <= 20 && s->cutting && was_out; k++) {
            const Vec3 at = vec3_lerp(s->base, s->tip, (float)k / 20);
            const float before_m =
                shape_gap(post, vec3_lerp(s->prev_base, s->prev_tip, (float)k / 20)).gap_m;
            if (before_m > 0) {
                deepest_m = fmaxf(deepest_m, -shape_gap(post, at).gap_m);
            }
        }
        cutting += s->cutting;
    }
    CHECK(cutting > 30);
    CHECK(deepest_m < 0.005f);
}

/* a stone where the falling cut comes by, 1.24 m up: hit by the steel, it flies */
TEST_F(Fencer, stone_in_the_air_is_knocked_away_by_the_blade) {
    cut(fixture);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture);
    for (int32_t i = 0; i < 17; i++) {
        step(fixture);
    }
    const Vec3 her = fixture->sim.world.ents[0].pos;
    REQUIRE(stones_add(&fixture->sim.stones, &fixture->sim.bodies,
                       (Vec3){ her.x + 0.85f, her.y, 1.34f }, (Vec3){ 0, 0, 0 }));
    const BodyId stone = fixture->sim.stones.ids[0];
    float mps = 0;
    for (int32_t i = 0; i < 10; i++) {
        step(fixture);
        const Bodies *b = &fixture->sim.bodies;
        const Vec3 vel = { b->vel_x[stone], b->vel_y[stone], b->vel_z[stone] };
        mps = fmaxf(mps, vec3_len(vel));
    }
    CHECK_INT(sword_of(fixture)->last_strike.body, stone);
    CHECK(mps > 5 && mps < 15);
}

/* one that lies on a ledge just under the cut is struck down on it, and not into it */
TEST_F(Fencer, struck_stone_stays_above_the_ground) {
    const float radius_m = 0.05f;
    /* two steps on, all of the ledge is before her */
    sim_place_hero(&fixture->sim, (Vec2){ 127.45f, 128 });
    cut(fixture); /* the draw */
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture);
    for (int32_t i = 0; i < 21; i++) {
        step(fixture);
    }
    Terrain *terrain = &fixture->sim.terrain;
    const SwordSweep *sweep = &sword_of(fixture)->sweep;
    const Vec3 by = vec3_sub(sweep->tip, sweep->prev_tip);
    const float ledge_m = sweep->tip.z + 1.2f * by.z;
    Vec3 at = vec3_add(vec3_lerp(sweep->base, sweep->tip, 0.8f), vec3_scale(by, 0.6f));
    at.z = ledge_m + radius_m;
    for (int32_t i = 0; i < MAP_POSTS * MAP_POSTS; i++) {
        terrain->height[i] = i % MAP_POSTS >= (int32_t)at.x ? ledge_m : 0;
    }
    terrain_update_height_bounds(terrain);
    Bodies *b = &fixture->sim.bodies;
    const BodyId stone =
        bodies_add(b, &(BodySpawn){ .pos = at, .radius_m = radius_m, .mass_kg = 1 });
    REQUIRE(stone != BODY_NONE);
    for (int32_t i = 0; i < 4 && sword_of(fixture)->steps_since_strike > 0; i++) {
        step(fixture);
    }
    CHECK_INT(sword_of(fixture)->last_strike.body, stone);
    CHECK(sword_of(fixture)->last_strike.normal.z > 0.3f);
    CHECK(b->pos_z[stone] > ledge_m + radius_m - 1e-4f);
}

/* who cuts grass takes its joules from the blow: the tip is slower for it, and stands when there
 * are none left */
TEST_F(Fencer, claimed_energy_slows_the_blade_and_all_of_it_stops_it) {
    cut(fixture);
    float mps = 0, twin_mps = 0;
    for (int32_t i = 0; i < DRAW_CUT_IN_STEPS; i++) {
        step(fixture);
        BladeCut *way = &fixture->sim.sword.cut;
        if (way->count > 0) {
            cut_claim(way, 0.3f * way->energy_j);
        }
        mps = fmaxf(mps, sword_of(fixture)->sweep.tip_mps);
        twin_mps = fmaxf(twin_mps, fixture->twin.sword.sweep.tip_mps);
    }
    CHECK(mps < 0.8f * twin_mps);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture);
    while (sword_of(fixture)->cut.count == 0 || sword_of(fixture)->sweep.tip_mps < 10) {
        step(fixture);
    }
    cut_claim(&fixture->sim.sword.cut, 1000);
    step(fixture);
    CHECK(sword_of(fixture)->stuck_s > 0);
    CHECK_NEAR(sword_of(fixture)->sweep.tip_mps, 0, 1e-3);
}

/* the last step of a cut has 1 J: who takes it ends the blow, but nothing holds the blade */
TEST_F(Fencer, slow_end_of_a_cut_does_not_stick) {
    cut(fixture);
    BladeCut *way = &fixture->sim.sword.cut;
    bool was_fast = false;
    for (int32_t i = 0; i < SIM_HZ && !(was_fast && way->energy_j < 3); i++) {
        step(fixture);
        was_fast = was_fast || way->energy_j > 50;
    }
    REQUIRE(way->count > 0 && way->energy_j > 0);
    CHECK(cut_claim(way, 1000) < 3);
    step(fixture);
    CHECK_NEAR(sword_of(fixture)->stuck_s, 0, 0);
    CHECK_INT(sword_of(fixture)->move, MOVE_GUARD);
}

/* without a cut there is nothing to be had */
TEST_F(Fencer, blade_at_rest_has_nothing_to_give) {
    cut(fixture);
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step(fixture);
        if (sword_of(fixture)->cut.count == 0) {
            CHECK_NEAR(cut_claim(&fixture->sim.sword.cut, 10), 0, 0);
        }
    }
}

/* 17.7 J for the wood: what lies behind gets the rest, the blow is slower, comes later and gets
 * its speed back */
TEST_F(Fencer, thin_post_slows_the_blow_for_a_moment) {
    add_post(&fixture->sim, 0.015f, &SURFACE_WOOD);
    colliders_add(&fixture->twin.colliders,
                  &(Shape){ .at = { START_M + 1, START_M }, .radius_m = 0.08f, .z1 = 0.6f },
                  &SURFACE_WOOD);
    cut(fixture);
    REQUIRE(come_to_strike(fixture, STRIKE_THROUGH));
    const HeroSword *sword = sword_of(fixture), *twin = &fixture->twin.sword;
    float paid_j = 0;
    do {
        paid_j += sword->last_strike.energy_j;
        CHECK_NEAR(sword->cut.energy_j,
                   fminf(sword->sweep.energy_j, BLOW_MAX_J) - sword->last_strike.energy_j, 0.1);
        CHECK(sword->pace < 1);
        step(fixture);
    } while (sword->steps_since_strike == 0 && paid_j < 100);
    CHECK_NEAR(paid_j, 25e3f * PI_F * 0.015f * 0.015f, 4);
    CHECK(sword->time_s < twin->time_s);
    const float slowed = sword->pace;
    step(fixture);
    CHECK(sword->pace > slowed);
    for (int32_t i = 0; i < SIM_HZ / 3; i++) {
        step(fixture);
    }
    CHECK_NEAR(sword->pace, 1, 1e-6);
    CHECK_INT(sword->inside, COLLIDER_NONE);
}

/* it was in the middle of getting back the speed the post took */
TEST_F(Fencer, next_move_begins_at_full_speed) {
    add_post(&fixture->sim, 0.03f, &SURFACE_WOOD);
    cut(fixture);
    REQUIRE(come_to_strike(fixture, STRIKE_THROUGH));
    fixture->in.pressed[ACT_ATTACK] = true;
    const HeroSword *sword = sword_of(fixture);
    float before = 1;
    for (int32_t i = 0; i < SIM_HZ && !sword->begun; i++) {
        before = sword->pace;
        step(fixture);
    }
    CHECK(before < 0.95f);
    CHECK_NEAR(sword->pace, 1, 1e-6);
}

/* wherever the step ends in it */
TEST_F(Fencer, thin_post_costs_the_same_in_one_step_and_in_two) {
    int32_t in_two = 0;
    for (int32_t i = 0; i < 12; i++) {
        const Shape post =
            shape_post((Vec3){ START_M + 0.8f, START_M + 0.03f * (float)(i - 3), 0 }, 0.02f, 2);
        const ColliderId id = colliders_add(&fixture->sim.colliders, &post, &SURFACE_WOOD);
        begin_again(&fixture->sim);
        cut(fixture);
        REQUIRE(come_to_strike(fixture, STRIKE_THROUGH));
        float paid_j = 0;
        int32_t steps = 0;
        for (; sword_of(fixture)->steps_since_strike == 0 && steps < 5; steps++) {
            paid_j += sword_of(fixture)->last_strike.energy_j;
            step(fixture);
        }
        CHECK_REL(paid_j, 25e3f * PI_F * 0.02f * 0.02f, 0.1);
        in_two += steps > 1;
        colliders_remove(&fixture->sim.colliders, id);
    }
    CHECK(in_two > 0);
}

/* what it hit took a part of the step, and she is so much later */
TEST_F(Fencer, light_stone_costs_the_blow_time) {
    cut(fixture);
    for (int32_t i = 0; i < 17; i++) {
        step(fixture);
    }
    const Vec3 her = fixture->sim.world.ents[0].pos;
    bodies_add(&fixture->sim.bodies, &(BodySpawn){ .pos = { her.x + 1, her.y, 1 },
                                                   .vel_mps = { 0, 0, 0.5f },
                                                   .radius_m = 0.12f,
                                                   .mass_kg = 0.05f });
    REQUIRE(come_to_strike(fixture, STRIKE_KNOCKED));
    const HeroSword *sword = sword_of(fixture);
    CHECK(sword->last_strike.share < 1);
    CHECK_NEAR(fixture->twin.sword.time_s - sword->time_s,
               (1 - sword->last_strike.share) * SIM_DT_S, 1e-5);
}

/* her trunk waits, and what she does next begins from rest */
TEST_F(Fencer, stuck_blade_can_be_put_away_and_her_trunk_waits) {
    add_post(&fixture->sim, 0.08f, &SURFACE_WOOD);
    cut(fixture);
    REQUIRE(come_to_strike(fixture, STRIKE_STUCK));
    fixture->in.pressed[ACT_SHEATHE] = true;
    const float chest = sword_of(fixture)->channel[SWORD_CHEST];
    step(fixture);
    CHECK_NEAR(sword_of(fixture)->channel[SWORD_CHEST], chest, 0);
    CHECK_NEAR(sword_of(fixture)->rate[SWORD_CHEST], 0, 0);
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        step(fixture);
    }
    CHECK_INT(sword_of(fixture)->move, MOVE_SHAKE_OFF);
}

/* a turn on the spot takes the hilt away from where it is held as a step does */
TEST_F(Fencer, turning_away_frees_the_blade) {
    add_post(&fixture->sim, 0.08f, &SURFACE_WOOD);
    cut(fixture);
    REQUIRE(come_to_strike(fixture, STRIKE_STUCK));
    fixture->in.move = (Vec2){ 0, 1 };
    step(fixture);
    fixture->in.move = (Vec2){ 0, 0 };
    int32_t stuck = 0;
    while (sword_of(fixture)->stuck_s > 0 && stuck < SIM_HZ) {
        step(fixture);
        stuck++;
    }
    CHECK(stuck < SIM_HZ / 5);
}

/* whichever way she goes: until the blade comes with her the hilt is in her hand and the sheath at
 * her hip */
TEST_F(Fencer, stuck_blade_stays_in_her_hand) {
    add_post(&fixture->sim, 0.08f, &SURFACE_WOOD);
    const HeroSword *sword = sword_of(fixture);
    const Vec3 *joint = fixture->sim.gait.body.joint;
    for (int32_t way = 0; way < 8; way++) {
        const float way_rad = (float)way * PI_F / 4;
        begin_again(&fixture->sim);
        fixture->in.move = (Vec2){ 0, 0 };
        cut(fixture);
        REQUIRE(come_to_strike(fixture, STRIKE_STUCK));
        fixture->in.move = (Vec2){ cosf(way_rad), sinf(way_rad) };
        for (int32_t i = 0; sword->stuck_s > 0 && i < SIM_HZ; i++) {
            const Vec3 palm =
                vec3_lerp(joint[JOINT_WRIST + SIDE_RIGHT], joint[JOINT_HAND + SIDE_RIGHT], 0.5f);
            CHECK_NEAR(vec3_len(vec3_sub(sword->sweep.base, palm)), 0.055, 0.02);
            const Vec3 mouth = vec3_sub(sword->sheath.mouth, joint[JOINT_PELVIS]);
            CHECK_NEAR(vec3_len(mouth), 0.26, 0.01);
            step(fixture);
        }
        step(fixture);
        CHECK_INT(sword->inside, COLLIDER_NONE);
    }
}

/* up to the moment the table has for its end */
TEST_F(Fencer, edge_cuts_to_the_end_of_the_blow) {
    cut(fixture); /* the draw */
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
    }
    cut(fixture);
    const HeroSword *sword = sword_of(fixture);
    float last_s = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture);
        last_s = sword->cut.count > 0 ? sword->time_s : last_s;
    }
    const SwordMove *move = &SWORD_MOVES[MOVE_FALLING_CUT];
    CHECK(last_s >= move->keys[move->cut_key].at_s);
}

/* turning round under a cut makes the tip faster over the ground, but gives the blow no more */
TEST_F(Fencer, blow_has_no_more_than_her_arms_give_it) {
    float sweep_j = 0, cut_j = 0;
    fixture->in.held[ACT_RUN] = true;
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        fixture->in.move = i / 20 % 2 == 0 ? (Vec2){ 1, 0 } : (Vec2){ -1, 0.1f };
        fixture->in.pressed[ACT_ATTACK] = i % 7 == 0;
        step(fixture);
        const HeroSword *sword = sword_of(fixture);
        sweep_j = fmaxf(sweep_j, sword->cut.count > 0 ? sword->sweep.energy_j : 0);
        cut_j = fmaxf(cut_j, sword->cut.energy_j);
        CHECK(sword->sweep.cutting || sword->cut.count == 0);
    }
    CHECK(sweep_j > BLOW_MAX_J + 5);
    CHECK_NEAR(cut_j, BLOW_MAX_J, 1e-3);
}

/* Keys at any moment between posts, rocks and stones: nothing but the blade in a blow is faster
 * than her own moves are, and the same keys end in the same state. */
TEST_F(Fencer, nothing_leaps_among_solid_things_and_a_replay_is_the_same) {
    Sim *sims[] = { &fixture->sim, &fixture->twin };
    for (int32_t i = 0; i < 2; i++) {
        for (int32_t k = 0; k < 40; k++) {
            const float round = TAU_F * (float)k / 8, away_m = 1 + 0.1f * (float)k;
            const Vec3 at = { START_M + away_m * cosf(round), START_M + away_m * sinf(round), 0 };
            const Shape post = shape_post(at, k % 3 == 0 ? 0.03f : 0.12f, 2);
            colliders_add(&sims[i]->colliders, &post, k % 2 ? &SURFACE_WOOD : &SURFACE_STONE);
        }
    }
    Rng rng;
    rng_seed(&rng, 12);
    int32_t strikes = 0;
    float wrist_mps = 0, tip_mps = 0;
    for (int32_t i = 0; i < PLAY_STEPS; i++) {
        if (rng_unit(&rng) < 1.0f / SIM_HZ) {
            const float way_rad = rng_range(&rng, 0, TAU_F);
            const float go = rng_unit(&rng) < 0.5f ? 1.0f : 0.0f;
            fixture->in.move = (Vec2){ go * cosf(way_rad), go * sinf(way_rad) };
            fixture->in.held[ACT_RUN] = rng_unit(&rng) < 0.3f;
        }
        if (i % (5 * SIM_HZ) == 0) {
            sim_place_hero(&fixture->sim, (Vec2){ START_M, START_M });
            sim_place_hero(&fixture->twin, (Vec2){ START_M, START_M });
        }
        fixture->in.pressed[ACT_ATTACK] = rng_unit(&rng) < 3.0f / SIM_HZ;
        step(fixture);
        const HeroSword *sword = sword_of(fixture);
        strikes += sword->steps_since_strike == 0;
        const Skeleton *body = &fixture->sim.gait.body;
        const int32_t wrist = JOINT_WRIST + SIDE_RIGHT;
        if (i % (5 * SIM_HZ) > 0) {
            const Vec3 by = vec3_sub(body->joint[wrist], body->prev[wrist]);
            wrist_mps = fmaxf(wrist_mps, vec3_len(by) * SIM_HZ);
            /* and so much faster as she turns with it */
            const float turns_mps = fabsf(fixture->sim.hero.turn_radps) * TIP_FROM_HER_M;
            tip_mps = fmaxf(tip_mps, sword->sweep.tip_mps - turns_mps);
        }
    }
    CHECK(strikes > PLAY_STEPS / (4 * SIM_HZ));
    CHECK(wrist_mps < 14 + RUN_MPS); /* over the ground, on the run too */
    CHECK(tip_mps < 25 + RUN_MPS);
    CHECK_INT(sim_hash(&fixture->sim), sim_hash(&fixture->twin));
}

/* all that decides how the blow goes on */
TEST_F(Fencer, how_the_blow_was_slowed_is_in_the_hash) {
    HeroSword *sword = &fixture->sim.sword;
    const uint32_t before = hero_sword_hash(sword);
    const HeroSword was = *sword;
    sword->pace = 0.5f;
    CHECK(hero_sword_hash(sword) != before);
    *sword = was;
    sword->stuck_s = 0.1f;
    CHECK(hero_sword_hash(sword) != before);
    *sword = was;
    sword->blow_is_over = true;
    CHECK(hero_sword_hash(sword) != before);
    *sword = was;
    sword->inside = 3;
    CHECK(hero_sword_hash(sword) != before);
    *sword = was;
    sword->cut.claimed_j = 1;
    CHECK(hero_sword_hash(sword) != before);
    *sword = was;
    sword->raised_rad = 0.1f;
    CHECK(hero_sword_hash(sword) != before);
    *sword = was;
    sword->steps_since_strike = 3;
    CHECK(hero_sword_hash(sword) != before);
}

static bool fencer_setup(Fencer *fixture) {
    if (!start_sim(&fixture->sim) || !start_sim(&fixture->twin)) {
        return false;
    }
    for (int32_t i = 0; i < 10; i++) {
        step(fixture);
    }
    return true;
}

static void fencer_teardown(Fencer *fixture) {
    sim_shutdown(&fixture->sim);
    sim_shutdown(&fixture->twin);
}

static bool start_sim(Sim *sim) {
    if (!sim_init_with_terrain(sim, &(SimConfig){ .seed = 1 }, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    const Vec3 start = { START_M, START_M, 0 };
    sim_set_hero(sim, world_add_entity(&sim->world, start, 0.22f, 1.65f));
    return true;
}

/* where all her cuts come by, a step ahead of her */
static void add_post(Sim *sim, float radius_m, const SurfaceProps *surface) {
    const Shape post = shape_post((Vec3){ START_M + 0.92f + radius_m, START_M, 0 }, radius_m, 2);
    colliders_add(&sim->colliders, &post, surface);
}

/* where she stood at first, the sword in its sheath */
static void begin_again(Sim *sim) {
    sim->hero.facing_rad = 0;
    sim_place_hero(sim, (Vec2){ START_M, START_M });
    hero_sword_put_on(&sim->sword, &sim->gait.body);
}

static void step(Fencer *f) {
    sim_step(&f->sim, &f->in);
    sim_step(&f->twin, &f->in);
    memset(f->in.pressed, 0, sizeof f->in.pressed);
}

static void cut(Fencer *f) {
    f->in.pressed[ACT_ATTACK] = true;
    step(f);
}

/* steps until the blade meets something, and tells whether it was in this way */
static bool come_to_strike(Fencer *f, StrikeKind kind) {
    for (int32_t i = 0; i < SIM_HZ && f->sim.sword.steps_since_strike > 0; i++) {
        step(f);
    }
    return f->sim.sword.steps_since_strike == 0 && f->sim.sword.last_strike.kind == kind;
}

static float tip_off_m(const Fencer *f) {
    return vec3_len(vec3_sub(f->sim.sword.sweep.tip, f->sim.world.ents[0].pos));
}
