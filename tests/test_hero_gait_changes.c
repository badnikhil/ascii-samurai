#include "check.h"

#include "clock.h"
#include "hero_gait.h"
#include "hero_gait_fixture.h"
#include "physics_constants.h"

static float jump(Walker *w, Vec2 vel_mps);

FIXTURE(Walker, walker_setup, walker_teardown)

/* told to look the other way she steps round on the spot, the head first, and her feet follow */
TEST_F(Walker, she_turns_on_the_spot_to_where_she_faces) {
    fixture->motion.facing_rad = 2.5f;
    move_for(fixture, (Vec2){ 0, 0 }, 6);
    const HeroGait *g = &fixture->gait;
    const float head = atan2f(g->body.head.fwd.y, g->body.head.fwd.x);
    const float chest = atan2f(g->body.chest.fwd.y, g->body.chest.fwd.x);
    CHECK(head > chest + 0.3f && chest > 0.3f);
    move_for(fixture, (Vec2){ 0, 0 }, 2 * SIM_HZ);
    CHECK_NEAR(atan2f(g->body.chest.fwd.y, g->body.chest.fwd.x), 2.5, 0.02);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 toes =
            vec3_sub(joint(fixture, JOINT_BALL, side), joint(fixture, JOINT_ANKLE, side));
        CHECK(g->foot[side].planted);
        CHECK_NEAR(atan2f(toes.y, toes.x), 2.5f + 0.21f * side_sign(side), 0.36);
    }
}

/* the last step is short, the feet come together, and then nothing moves any more */
TEST_F(Walker, after_a_stop_she_stands_with_her_feet_together) {
    const float speeds_mps[] = { 1.35f, 4.5f };
    for (int32_t i = 0; i < 2; i++) {
        move_for(fixture, (Vec2){ speeds_mps[i], 0 }, SETTLE_STEPS + 7);
        move_for(fixture, (Vec2){ 0, 0 }, 2 * SIM_HZ);
        const Vec3 left = joint(fixture, JOINT_ANKLE, SIDE_LEFT);
        const Vec3 right = joint(fixture, JOINT_ANKLE, SIDE_RIGHT);
        CHECK(fixture->gait.foot[SIDE_LEFT].planted && fixture->gait.foot[SIDE_RIGHT].planted);
        CHECK_NEAR(left.x, right.x, 0.15);
        CHECK_NEAR(left.y - right.y, 0.17, 0.08);
        CHECK_NEAR((left.x + right.x) / 2, fixture->motion.pos.x, 0.08);
        move_for(fixture, (Vec2){ 0, 0 }, SIM_HZ);
        const Vec3 hand = joint(fixture, JOINT_HAND, SIDE_LEFT);
        move_on(fixture, (Vec2){ 0, 0 });
        CHECK_NEAR(vec3_len(vec3_sub(joint(fixture, JOINT_HAND, SIDE_LEFT), hand)), 0, 1e-4);
        CHECK_NEAR(joint(fixture, JOINT_ANKLE, SIDE_LEFT).x, left.x, 1e-4);
    }
}

/* Stopped dead with both feet where they belong, at any point of her stride and still in full
 * swing: hips and arms go by the stride, so it must not leap to where it waits for the next step.
 */
TEST_F(Walker, stride_does_not_leap_when_she_comes_to_rest) {
    move_for(fixture, (Vec2){ 0, 0 }, SETTLE_STEPS);
    const HeroGait stands = fixture->gait;
    for (int32_t i = 0; i < 20; i++) {
        const float at = (float)i / 20;
        fixture->gait = stands;
        fixture->gait.phase = at;
        fixture->gait.vigour = 1;
        move_on(fixture, (Vec2){ 0, 0 });
        CHECK_NEAR(remainderf(fixture->gait.phase - at, 1), 0, 0.06); /* 0.03 at a run */
        move_for(fixture, (Vec2){ 0, 0 }, SIM_HZ);
        CHECK_NEAR(remainderf(fixture->gait.phase - stands.phase, 1), 0, 1e-3);
    }
}

/* Into every push: forward to speed up, inwards in a bend. 0.6 a / g of 0.53 m of trunk, of which
 * the lower half leans half as far: 5 cm at 2 m/s^2, 7 cm at 3. */
TEST_F(Walker, she_leans_into_what_pushes_her) {
    move_for(fixture, (Vec2){ 3, 0 }, SETTLE_STEPS);
    const float steady_m =
        joint(fixture, JOINT_NECK, SIDE_LEFT).x - joint(fixture, JOINT_PELVIS, SIDE_LEFT).x;
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        move_on(fixture, (Vec2){ 3 + (float)i * SIM_DT_S * 2, 0 });
    }
    const float pushing_m =
        joint(fixture, JOINT_NECK, SIDE_LEFT).x - joint(fixture, JOINT_PELVIS, SIDE_LEFT).x;
    CHECK_NEAR(pushing_m - steady_m, 0.052, 0.012);
    const float turn_radps = 1; /* 3 m/s round a circle of 3 m, to the left: 3 m/s^2 */
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        const float way = (float)i * SIM_DT_S * turn_radps;
        move_on(fixture, (Vec2){ 3 * cosf(way), 3 * sinf(way) });
    }
    const Vec3 lean =
        vec3_sub(joint(fixture, JOINT_NECK, SIDE_LEFT), joint(fixture, JOINT_PELVIS, SIDE_LEFT));
    const float way = 2 * turn_radps;
    CHECK_NEAR(-lean.x * sinf(way) + lean.y * cosf(way), 0.077, 0.015);
}

/* Froude number v^2 / (g l) = 0.5 is 2.07 m/s; 0.1 m/s either way of it she keeps what she does */
TEST_F(Walker, she_changes_to_a_run_at_froude_one_half) {
    const float change_mps = sqrtf(0.5f * GRAVITY_MPS2 * LEG_M);
    const struct {
        float speed_mps;
        bool flies;
    } runs[] = { { change_mps + 0.05f, false },
                 { change_mps + 0.15f, true },
                 { change_mps - 0.05f, true },
                 { change_mps - 0.15f, false } };
    for (int32_t i = 0; i < 4; i++) {
        CHECK((watch(fixture, runs[i].speed_mps, 4).airborne > 0.05f) == runs[i].flies);
    }
}

TEST_F(Walker, both_feet_come_down_out_of_a_jump_on_the_spot) {
    move_for(fixture, (Vec2){ 0, 0 }, SIM_HZ);
    const float highest_ankle_m = jump(fixture, (Vec2){ 0, 0 });
    CHECK(highest_ankle_m > 0.8f);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        CHECK(fixture->gait.foot[side].planted);
        CHECK_NEAR(joint(fixture, JOINT_BALL, side).z, 0, 0.01);
    }
}

/* She lands on the foot that is ahead and steps on with the other. Dragged along with both feet on
 * the ground she had her legs behind her. */
TEST_F(Walker, she_runs_on_out_of_a_running_jump) {
    const Vec2 run = { 4.5f, 0 };
    for (int32_t start = 0; start < 8; start++) { /* moments of the stride to jump at */
        move_for(fixture, run, SETTLE_STEPS / 4 + 5);
        jump(fixture, run);
        const Foot *foot = fixture->gait.foot;
        CHECK(foot[SIDE_LEFT].planted != foot[SIDE_RIGHT].planted);
        const int32_t first = foot[SIDE_LEFT].planted ? SIDE_LEFT : SIDE_RIGHT;
        move_for(fixture, run, 8); /* its stance has just begun: it carries her for 0.18 s */
        CHECK(foot[first].planted);
        for (int32_t i = 0; i < SIM_HZ; i++) {
            move_on(fixture, run);
            const float ahead_m = fmaxf(joint(fixture, JOINT_ANKLE, SIDE_LEFT).x,
                                        joint(fixture, JOINT_ANKLE, SIDE_RIGHT).x);
            CHECK(ahead_m > joint(fixture, JOINT_PELVIS, SIDE_LEFT).x - 0.35f);
        }
    }
}

/* up at 4 m/s and down again; returns how high her left ankle came */
static float jump(Walker *w, Vec2 vel_mps) {
    HeroMotion *m = &w->motion;
    float highest_ankle_m = 0;
    m->grounded = false;
    m->vel.z = 4;
    while (!m->grounded) {
        m->vel.z -= GRAVITY_MPS2 * SIM_DT_S;
        m->pos.z = fmaxf(m->pos.z + m->vel.z * SIM_DT_S, 0);
        m->grounded = m->pos.z <= 0;
        m->vel.z = m->grounded ? 0 : m->vel.z;
        move_on(w, vel_mps);
        check_bone_lengths(w);
        highest_ankle_m = fmaxf(highest_ankle_m, joint(w, JOINT_ANKLE, SIDE_LEFT).z);
    }
    return highest_ankle_m;
}
