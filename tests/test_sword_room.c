/* Her cuts before solid things, from wherever she stands: none goes through, what is hard throws
 * the blade back and not into her, and she makes herself the room she needs. */
#include "check.h"

#include "clock.h"
#include "hero_sword_hold.h"
#include "rng.h"
#include "rotation.h"
#include "sim.h"
#include "sword_room.h"

#define MAP_POSTS 256
#define START_M 128.0f
#define CUTS 20
#define THING_COUNT 5
#define SLACK_M 0.012f /* a point of the blade between two places it was tried at */
#define PALM_M 0.055f  /* of the hand on the hilt, behind the guard */
#define ARMS_J 0.1f    /* a blade that hardly moved goes on with her arms */
#define BEHIND_M 0.1f  /* her hand at her side, when she goes on past a blade that is stuck */
#define TRUNK_M 0.07f
#define ELBOW_MPS 14.0f /* in free air 12 */
#define ROOM_M 0.8f     /* where she wants what she cuts at */

typedef struct {
    Sim sim;
    Input in;
    ColliderId thing;
} Yard;

typedef struct { /* where she stands: the thing's surface is gap_m from the middle of her */
    float gap_m;
    float aside_rad; /* it is so far to her left; a wall: she looks so far past its face */
    float faces_rad; /* a wall, which cannot be turned: how far along it she stands instead */
} Place;

typedef struct { /* what went wrong, in steps, and that there was something to see */
    int32_t blade_in, arms_in, guard_in, in_trunk, behind_her, elbow_whips;
    int32_t thrown_faster; /* the blade, than it came */
    int32_t cuts, strikes;
    float came_with_j, raised_rad; /* in the step before */
    SwordHold held;
} Faults;

static bool yard_setup(Yard *yard);
static void yard_teardown(Yard *yard);
static void stand(Yard *yard, int32_t kind, Place place);
static Shape thing_at(int32_t kind, Place place);
static void step(Yard *yard, bool cuts);
static void note_faults(const Yard *yard, Faults *faults);
static float held_energy_j(const Faults *before, const HeroSword *sword);
static bool in_blow(const HeroSword *sword);
static float depth_m(const Yard *yard, Vec3 from, Vec3 to);
static Vec3 shoulders(const Yard *yard);
static float off_trunk_m(const Yard *yard);
static float elbow_mps(const Yard *yard);
static float room_m(const Yard *yard);

FIXTURE(Yard, yard_setup, yard_teardown)

enum { THIN_POST, THICK_POST, WALL, ROCK, LOW_ROCK };

/* J twenty times: at a pace, and as fast as the finger goes */
TEST_F(Yard, twenty_cuts_from_anywhere_never_go_through_and_never_back_into_her) {
    Rng rng;
    rng_seed(&rng, 21);
    Faults faults = { 0 };
    const int32_t places = test_share(60);
    for (int32_t i = 0; i < places; i++) {
        const Place place = { rng_range(&rng, 0.23f, 1.4f), rng_range(&rng, -1, 1),
                              rng_range(&rng, -PI_F, PI_F) };
        const int32_t kind = i % THING_COUNT, every = 40 + i % 3 * 10;
        stand(fixture, kind, place);
        for (int32_t k = 0; k < CUTS * every; k++) {
            step(fixture, k % every == 0);
            note_faults(fixture, &faults);
        }
    }
    CHECK_INT(faults.blade_in, 0);
    CHECK_INT(faults.arms_in, 0);
    CHECK_INT(faults.guard_in, 0);
    CHECK_INT(faults.in_trunk, 0);
    CHECK_INT(faults.behind_her, 0);
    CHECK_INT(faults.elbow_whips, 0);
    CHECK_INT(faults.thrown_faster, 0);
    CHECK(faults.cuts > places * CUTS * 9 / 10);
    CHECK(faults.strikes > faults.cuts / 5);
}

/* nearer than the blade needs she steps back, further away forward; she never turns for it */
TEST_F(Yard, she_comes_to_where_the_blade_meets_it) {
    static const float FROM_M[] = { 0.23f, 0.5f, 0.8f, 1.0f, 1.5f };
    for (int32_t i = 0; i < 5; i++) {
        stand(fixture, THICK_POST, (Place){ FROM_M[i], 0, 2 });
        for (int32_t k = 0; k < 6 * 60; k++) {
            step(fixture, k % 60 == 0);
            CHECK_NEAR(fixture->sim.gait.facing_rad, 2, 1e-3);
        }
        CHECK_NEAR(room_m(fixture), ROOM_M, 0.03);
    }
}

/* a key that leads her into it does nothing, one that leads her away does */
TEST_F(Yard, key_held_towards_a_wall_does_not_press_her_blow_into_it) {
    Faults faults = { 0 };
    stand(fixture, WALL, (Place){ 0.23f, 0, 0 });
    fixture->in.move = (Vec2){ 1, 0 };
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step(fixture, i == 30);
        note_faults(fixture, &faults);
    }
    CHECK_INT(faults.blade_in + faults.arms_in + faults.guard_in, 0);
    CHECK(faults.strikes > 0);
    CHECK_NEAR(room_m(fixture), ROOM_M, 0.1);
    fixture->in.move = (Vec2){ -1, 0 };
    step(fixture, true);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture, false);
    }
    CHECK(room_m(fixture) > ROOM_M + 0.5f);
}

/* she draws when her hand has room for it, and that very cut meets the wall */
TEST_F(Yard, draw_with_her_nose_at_a_wall_meets_it_with_the_blade_and_not_her_hand) {
    stand(fixture, WALL, (Place){ 0.23f, 0, 0 });
    const HeroSword *sword = &fixture->sim.sword;
    step(fixture, true);
    float deepest_m = 0;
    int32_t steps = 1;
    for (; steps < SIM_HZ && sword->steps_since_strike > 0; steps++) {
        step(fixture, false);
        const Vec3 palm = vec3_sub(sword->sweep.base, vec3_scale(sword->axes.fwd, PALM_M));
        deepest_m = fmaxf(deepest_m, depth_m(fixture, sword->sweep.base, palm));
    }
    CHECK_NEAR(deepest_m, 0, 1e-6);
    CHECK_INT(sword->last_strike.collider, fixture->thing);
    CHECK_INT(sword->move, MOVE_DRAW_CUT);
    CHECK(steps < 0.75f * SIM_HZ);
}

/* a post at her right shoulder is where she would raise it: she cuts from the left below */
TEST_F(Yard, cut_without_room_gives_way_to_the_other) {
    stand(fixture, THICK_POST, (Place){ 1.2f, 0, 0 });
    step(fixture, true);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture, false);
    }
    const Entity *her = &fixture->sim.world.ents[0];
    colliders_remove(&fixture->sim.colliders, fixture->thing);
    const Shape post = shape_post((Vec3){ her->pos.x - 0.15f, her->pos.y - 0.33f, 0 }, 0.12f, 3);
    fixture->thing = colliders_add(&fixture->sim.colliders, &post, &SURFACE_WOOD);
    const Skeleton *body = &fixture->sim.gait.body;
    const HeroSword *sword = &fixture->sim.sword;
    CHECK(!sword_has_room(sword, body, &fixture->sim.colliders, MOVE_FALLING_CUT));
    CHECK(sword_has_room(sword, body, &fixture->sim.colliders, MOVE_RISING_CUT));
    step(fixture, true);
    CHECK_INT(sword->move, MOVE_RISING_CUT);
}

/* nor is there room where only her arms would be in it */
TEST_F(Yard, cut_needs_room_for_her_arms_too) {
    stand(fixture, THICK_POST, (Place){ 5, 0, 0 });
    const Skeleton *body = &fixture->sim.gait.body;
    const HeroSword *sword = &fixture->sim.sword;
    CHECK(sword_has_room(sword, body, &fixture->sim.colliders, MOVE_RUNNING_CUT));
    const SwordMove *move = &SWORD_MOVES[MOVE_RUNNING_CUT];
    const float *key = move->keys[0].channel;
    const Vec3 hilt =
        hero_sword_free_hold((SwordPlace){ move->from_deg * RAD_PER_DEG,
                                           key[SWORD_ARM] * RAD_PER_DEG, key[SWORD_REACH], PI_F })
            .base;
    const Vec3 arm = rotation_apply((Vec3){ 0, 0, key[SWORD_CHEST] * RAD_PER_DEG },
                                    body_axes_vector(&body->chest, hilt));
    const Vec3 at = vec3_add(shoulders(fixture), vec3_scale(arm, 0.4f));
    const Shape ball = shape_ball(at, 0.06f);
    colliders_add(&fixture->sim.colliders, &ball, &SURFACE_STONE);
    CHECK(!sword_has_room(sword, body, &fixture->sim.colliders, MOVE_RUNNING_CUT));
}

/* squeezed between two things she holds it almost upright */
TEST_F(Yard, on_guard_the_point_goes_as_high_as_it_must) {
    stand(fixture, WALL, (Place){ 0.4f, 0, 0 });
    const Skeleton *body = &fixture->sim.gait.body;
    const float raise_rad = sword_guard_raise(&fixture->sim.sword, body, &fixture->sim.colliders);
    CHECK(raise_rad > 50 * RAD_PER_DEG);
    CHECK(raise_rad < 90 * RAD_PER_DEG);
}

/* no further than it must, and not at all when nothing is there */
TEST_F(Yard, on_guard_the_point_is_raised_off_what_stands_before_her) {
    stand(fixture, WALL, (Place){ 0.8f, 0, 0 });
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        step(fixture, i == 0);
    }
    const HeroSword *sword = &fixture->sim.sword;
    const Shape *wall = &colliders_get(&fixture->sim.colliders, fixture->thing)->shape;
    CHECK_INT(sword->move, MOVE_GUARD);
    CHECK(sword->raised_rad > 0.2f);
    CHECK_NEAR(shape_gap(wall, sword->sweep.tip).gap_m, 0.03, 0.02);
    colliders_remove(&fixture->sim.colliders, fixture->thing);
    float before_rad = sword->raised_rad;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        step(fixture, false);
        CHECK(before_rad - sword->raised_rad < 0.1f); /* it sinks, it does not jump */
        before_rad = sword->raised_rad;
    }
    CHECK_NEAR(sword->raised_rad, 0, 1e-6);
}

static bool yard_setup(Yard *yard) {
    if (!sim_init_with_terrain(&yard->sim, &(SimConfig){ .seed = 1 }, MAP_POSTS, MAP_POSTS)) {
        return false;
    }
    const Vec3 start = { START_M, START_M, 0 };
    sim_set_hero(&yard->sim, world_add_entity(&yard->sim.world, start, 0.22f, 1.65f));
    yard->in = input_neutral();
    yard->thing = COLLIDER_NONE;
    return true;
}

static void yard_teardown(Yard *yard) {
    sim_shutdown(&yard->sim);
}

/* the sword in its sheath */
static void stand(Yard *yard, int32_t kind, Place place) {
    Sim *sim = &yard->sim;
    if (yard->thing != COLLIDER_NONE) {
        colliders_remove(&sim->colliders, yard->thing);
    }
    sim->hero.facing_rad = kind == WALL ? place.aside_rad : place.faces_rad;
    sim_place_hero(sim, (Vec2){ START_M, START_M });
    hero_sword_put_on(&sim->sword, &sim->gait.body);
    const Shape shape = thing_at(kind, place);
    yard->thing =
        colliders_add(&sim->colliders, &shape, kind == THIN_POST ? &SURFACE_WOOD : &SURFACE_STONE);
    step(yard, false);
}

static Shape thing_at(int32_t kind, Place place) {
    static const float RADIUS_M[THING_COUNT] = { 0.08f, 0.2f, 0.4f, 0.45f, 0.35f };
    const float radius_m = RADIUS_M[kind], off_m = place.gap_m + radius_m;
    const float way_rad = place.faces_rad + place.aside_rad;
    Vec3 at = { START_M + off_m * cosf(way_rad), START_M + off_m * sinf(way_rad), 0 };
    switch (kind) {
    case WALL:
        at = (Vec3){ START_M + off_m, START_M + 0.4f * place.faces_rad, 0 };
        return shape_wall(at, (Vec2){ radius_m, 1.2f }, 2);
    case ROCK: at.z = 0.9f; return shape_ball(at, radius_m);
    case LOW_ROCK: at.z = 0.3f; return shape_ball(at, radius_m);
    default: return shape_post(at, radius_m, 2);
    }
}

static void step(Yard *yard, bool cuts) {
    yard->in.pressed[ACT_ATTACK] = cuts;
    sim_step(&yard->sim, &yard->in);
}

static void note_faults(const Yard *yard, Faults *faults) {
    const HeroSword *sword = &yard->sim.sword;
    const SwordSweep *s = &sword->sweep;
    const bool strikes = sword->steps_since_strike == 0;
    const bool cuts_it =
        sword->inside != COLLIDER_NONE || (strikes && sword->last_strike.kind == STRIKE_THROUGH);
    if (in_blow(sword)) {
        faults->blade_in += !cuts_it && depth_m(yard, s->base, s->tip) > SLACK_M;
        faults->arms_in += depth_m(yard, shoulders(yard), s->base) > SLACK_M;
    }
    /* the point is no longer on its way up */
    const bool is_still = sword->raised_rad == faults->raised_rad;
    const bool rests = sword->move == MOVE_GUARD && sword->time_s > 0.35f && is_still;
    faults->raised_rad = sword->raised_rad;
    faults->guard_in += rests && depth_m(yard, s->base, s->tip) > 0.005f;
    if (sword->steps_since_strike < SWORD_TRAIL_STEPS && !SWORD_MOVES[sword->move].in_line) {
        const Vec3 hilt = vec3_sub(s->base, shoulders(yard));
        faults->in_trunk += off_trunk_m(yard) < TRUNK_M;
        faults->behind_her += vec3_dot(hilt, yard->sim.gait.body.chest.fwd) < -BEHIND_M;
        faults->elbow_whips += elbow_mps(yard) > ELBOW_MPS;
    }
    if (sword->steps_since_strike == 1 && sword->last_strike.kind == STRIKE_THROWN) {
        /* in her hands: her trunk may go on turning */
        faults->thrown_faster += held_energy_j(faults, sword) > faults->came_with_j + ARMS_J;
    }
    faults->came_with_j = s->energy_j;
    faults->held = sword->held;
    faults->cuts += sword->begun && SWORD_MOVES[sword->move].cut_key > 0;
    faults->strikes += strikes;
}

/* of its way in her hands since the step before */
static float held_energy_j(const Faults *before, const HeroSword *sword) {
    const SwordHold *from = &before->held, *to = &sword->held;
    const Vec3 base = vec3_sub(to->base, from->base);
    const Vec3 turned = vec3_scale(vec3_sub(to->axes.fwd, from->axes.fwd), BLADE_M);
    return sword_energy_j(vec3_scale(base, SIM_HZ), vec3_scale(vec3_add(base, turned), SIM_HZ));
}

static bool in_blow(const HeroSword *sword) {
    const SwordMove *move = &SWORD_MOVES[sword->move];
    return move->cut_key > 0 && !sword->blow_is_over && sword->stuck_s == 0 &&
           sword->time_s > move->keys[move->cut_key - 1].at_s &&
           sword->time_s < move->keys[move->cut_key].at_s;
}

/* how deep the line between the two is in the thing, at 31 places */
static float depth_m(const Yard *yard, Vec3 from, Vec3 to) {
    const Shape *thing = &colliders_get(&yard->sim.colliders, yard->thing)->shape;
    float deepest_m = 0;
    for (int32_t i = 0; i <= 30; i++) {
        const Vec3 at = vec3_lerp(from, to, (float)i / 30);
        deepest_m = fmaxf(deepest_m, -shape_gap(thing, at).gap_m);
    }
    return deepest_m;
}

static Vec3 shoulders(const Yard *yard) {
    const Vec3 *joint = yard->sim.gait.body.joint;
    return vec3_lerp(joint[JOINT_SHOULDER + SIDE_LEFT], joint[JOINT_SHOULDER + SIDE_RIGHT], 0.5f);
}

/* the blade from the line up the middle of her trunk */
static float off_trunk_m(const Yard *yard) {
    const SwordSweep *s = &yard->sim.sword.sweep;
    const Vec3 hips = yard->sim.gait.body.joint[JOINT_PELVIS], neck = shoulders(yard);
    float nearest_m = 1;
    for (int32_t i = 0; i <= 20; i++) {
        const Vec3 at = vec3_lerp(hips, neck, (float)i / 20);
        const Vec3 blade = vec3_sub(s->tip, s->base);
        const float out = vec3_dot(vec3_sub(at, s->base), blade) / vec3_dot(blade, blade);
        const Vec3 on_it = vec3_lerp(s->base, s->tip, clampf(out, 0, 1));
        nearest_m = fminf(nearest_m, vec3_len(vec3_sub(at, on_it)));
    }
    return nearest_m;
}

/* the faster one, against her hips */
static float elbow_mps(const Yard *yard) {
    const Skeleton *body = &yard->sim.gait.body;
    const Vec3 hips_by = vec3_sub(body->joint[JOINT_PELVIS], body->prev[JOINT_PELVIS]);
    float mps = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 by = vec3_sub(body->joint[JOINT_ELBOW + side], body->prev[JOINT_ELBOW + side]);
        mps = fmaxf(mps, vec3_len(vec3_sub(by, hips_by)) * SIM_HZ);
    }
    return mps;
}

static float room_m(const Yard *yard) {
    const Vec3 at = yard->sim.world.ents[0].pos;
    const Shape *thing = &colliders_get(&yard->sim.colliders, yard->thing)->shape;
    return shape_footprint_gap(thing, (Vec2){ at.x, at.y }).gap_m;
}
