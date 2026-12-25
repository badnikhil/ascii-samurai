#include "check.h"

#include "clock.h"
#include "hero_sword_fixture.h"
#include "rng.h"
#include "sim.h"

#define PASSES 36
#define LOWER_M 0.65f

typedef struct { /* the most, in a third of a second from a press on */
    float palm_off_m, joint_mps;
} Pass;

static float palm_off(const Fencer *f, int32_t side, float behind_guard_m);
static float arm_straight(const Skeleton *body, int32_t side);
static Pass raise_after_a_cut(Fencer *f, int32_t moment);
static Pass raise_out_of_a_run(Fencer *f, int32_t moment);
static Pass watch_raise(Fencer *f);

FIXTURE(Fencer, fencer_setup, fencer_teardown)

TEST_F(Fencer, both_fists_hold_the_hilt) {
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, SIM_HZ);
    Rng rng;
    rng_seed(&rng, 5);
    float right_m = 0, left_m = 0;
    int32_t held = 0;
    for (int32_t i = 0; i < PLAY_STEPS; i++) {
        press_at_random(fixture, &rng);
        step(fixture);
        const float *channel = sword_of(fixture)->channel;
        if (channel[SWORD_RIGHT] > 0.999f) {
            right_m = fmaxf(right_m, palm_off(fixture, SIDE_RIGHT, 0.055f));
        }
        if (channel[SWORD_LEFT] > 0.999f) {
            left_m = fmaxf(left_m, palm_off(fixture, SIDE_LEFT, 0.22f));
            held++;
        }
    }
    CHECK(held > PLAY_STEPS / 10);
    CHECK(right_m < 0.01f);
    CHECK(left_m < 0.01f);
}

/* arms reach for the hilt by bending, never by growing */
TEST_F(Fencer, arms_keep_the_length_of_their_bones) {
    Rng rng;
    rng_seed(&rng, 21);
    float off_m = 0;
    for (int32_t i = 0; i < PLAY_STEPS; i++) {
        press_at_random(fixture, &rng);
        step(fixture);
        const Vec3 *joint = fixture->sim.gait.body.joint;
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const Vec3 elbow = joint[JOINT_ELBOW + side], wrist = joint[JOINT_WRIST + side];
            const float upper_m = vec3_len(vec3_sub(elbow, joint[JOINT_SHOULDER + side]));
            const float fore_m = vec3_len(vec3_sub(wrist, elbow));
            const float hand_m = vec3_len(vec3_sub(joint[JOINT_HAND + side], wrist));
            off_m = fmaxf(off_m, fabsf(upper_m - UPPER_ARM_M));
            off_m = fmaxf(off_m, fmaxf(fabsf(fore_m - FOREARM_M), fabsf(hand_m - HAND_M)));
        }
    }
    CHECK(off_m < 0.002f);
}

/* Raised for a cut right after the last one, or out of a run broken off as it began, the hilt
 * passes close by a shoulder: no nearer than a folded arm holds it ... */
TEST_F(Fencer, hilt_passes_her_shoulders_with_both_fists_on_it) {
    for (int32_t moment = 0; moment < 2 * PASSES; moment++) {
        const Pass pass = moment < PASSES ? raise_after_a_cut(fixture, moment)
                                          : raise_out_of_a_run(fixture, moment - PASSES);
        CHECK(pass.palm_off_m < 0.01f);
    }
}

/* ... and not so near that her elbow whips round: 13 m/s if it folds as far as it can, 10 if not */
TEST_F(Fencer, elbow_does_not_whip_as_the_hilt_passes_her_shoulder) {
    for (int32_t moment = 0; moment < PASSES; moment++) {
        CHECK(raise_out_of_a_run(fixture, moment).joint_mps < 12);
    }
}

/* on guard both elbows hang below the straight line from shoulder to wrist, each on its side */
TEST_F(Fencer, elbows_hang_down_and_out_on_guard) {
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, 2 * SIM_HZ);
    const Skeleton *body = &fixture->sim.gait.body;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 *joint = body->joint;
        const Vec3 middle =
            vec3_lerp(joint[JOINT_SHOULDER + side], joint[JOINT_WRIST + side], 0.56f);
        const Vec3 off = vec3_sub(joint[JOINT_ELBOW + side], middle);
        CHECK(off.z < -0.05f);
        CHECK(vec3_dot(off, body->chest.left) * side_sign(side) > 0);
    }
}

/* she draws the sheath back, so that her arm stays bent: 145 degrees between the bones */
TEST_F(Fencer, arm_stays_bent_as_she_draws_and_sheathes) {
    float straight = -1;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        fixture->in.pressed[ACT_ATTACK] = i == 0;
        fixture->in.pressed[ACT_SHEATHE] = i == 2 * SIM_HZ;
        step(fixture);
        const HeroSword *sword = sword_of(fixture);
        const bool goes_in = sword->move == MOVE_SHEATHE && sword->time_s > 0;
        if (sword->move == MOVE_DRAW || goes_in) {
            straight = fmaxf(straight, arm_straight(&fixture->sim.gait.body, SIDE_RIGHT));
        }
    }
    CHECK(straight > 0 && straight < cosf(35 * PI_F / 180));
}

TEST_F(Fencer, left_hand_holds_the_sheath_as_she_draws) {
    press(fixture, ACT_ATTACK);
    float off_m = 1;
    while (sword_of(fixture)->move == MOVE_DRAW) {
        const Vec3 *joint = fixture->sim.gait.body.joint;
        const Vec3 palm =
            vec3_lerp(joint[JOINT_WRIST + SIDE_LEFT], joint[JOINT_HAND + SIDE_LEFT], 0.5f);
        off_m = vec3_len(vec3_sub(palm, sword_of(fixture)->sheath.mouth));
        step(fixture);
    }
    CHECK(off_m < 0.03f);
}

/* Every moment of cut after cut, held again with the ground so much higher that it lifts
 * the sword: where the hilt is close by her shoulder, keeping off the shoulder must not press it
 * down again. */
TEST_F(Fencer, ground_lifts_a_hilt_that_is_close_by_her_shoulder) {
    press(fixture, ACT_ATTACK);
    float deepest_m = 0;
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        fixture->in.pressed[ACT_ATTACK] = i % (SIM_HZ / 2) == 0;
        step(fixture);
        HeroSword sword = fixture->sim.sword;
        Skeleton body = fixture->sim.gait.body;
        for (int32_t k = 0; k < JOINT_COUNT; k++) {
            body.joint[k].z -= LOWER_M;
        }
        hero_sword_hold(&sword, &body, &(SwordSurroundings){ .terrain = &fixture->sim.terrain },
                        SIM_DT_S);
        deepest_m = fmaxf(deepest_m, -sword.sweep.tip.z);
    }
    CHECK(deepest_m < 0.001f);
}

/* how far the middle of her fist is from its place on the hilt */
static float palm_off(const Fencer *f, int32_t side, float behind_guard_m) {
    const HeroSword *sword = &f->sim.sword;
    const Vec3 *joint = f->sim.gait.body.joint;
    const Vec3 palm = vec3_lerp(joint[JOINT_WRIST + side], joint[JOINT_HAND + side], 0.5f);
    const Vec3 grip = vec3_sub(sword->sweep.base, vec3_scale(sword->axes.fwd, behind_guard_m));
    return vec3_len(vec3_sub(palm, grip));
}

/* cosine of the angle by which the elbow bends */
static float arm_straight(const Skeleton *body, int32_t side) {
    const Vec3 elbow = body->joint[JOINT_ELBOW + side];
    const Vec3 upper = vec3_sub(elbow, body->joint[JOINT_SHOULDER + side]);
    return vec3_dot(vec3_norm(upper), vec3_norm(vec3_sub(body->joint[JOINT_WRIST + side], elbow)));
}

static Pass raise_after_a_cut(Fencer *f, int32_t moment) {
    press(f, ACT_ATTACK);
    wait_steps(f, 2 * SIM_HZ);
    press(f, ACT_ATTACK);
    wait_steps(f, SIM_HZ / 2 + moment);
    return watch_raise(f);
}

/* the sword carried for 10 to 20 steps, then on guard for 1 to 6 */
static Pass raise_out_of_a_run(Fencer *f, int32_t moment) {
    sim_place_hero(&f->sim, (Vec2){ START_M, START_M });
    f->sim.outfit = (HeroCloth){ 0 };
    press(f, ACT_ATTACK);
    wait_steps(f, 2 * SIM_HZ);
    walk(f, true);
    come_to(f, MOVE_CARRY);
    wait_steps(f, 10 + 2 * (moment / 6));
    f->in.move = (Vec2){ 0, 0 };
    f->sim.world.ents[0].vel = (Vec3){ 0, 0, 0 };
    come_to(f, MOVE_GUARD);
    wait_steps(f, moment % 6);
    return watch_raise(f);
}

static Pass watch_raise(Fencer *f) {
    Pass most = { 0 };
    f->in.pressed[ACT_ATTACK] = true;
    for (int32_t i = 0; i < SIM_HZ / 3; i++) {
        const Place her = { f->sim.world.ents[0].pos, f->sim.gait.heading_rad };
        step(f);
        const float *channel = sword_of(f)->channel;
        if (channel[SWORD_RIGHT] > 0.999f) {
            most.palm_off_m = fmaxf(most.palm_off_m, palm_off(f, SIDE_RIGHT, 0.055f));
        }
        if (channel[SWORD_LEFT] > 0.999f) {
            most.palm_off_m = fmaxf(most.palm_off_m, palm_off(f, SIDE_LEFT, 0.22f));
        }
        if (!sword_of(f)->sweep.cutting) {
            most.joint_mps = fmaxf(most.joint_mps, fastest_joint_mps(f, &her));
        }
    }
    return most;
}
