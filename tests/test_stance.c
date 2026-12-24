/* A posture of anybody, by hips, feet and sword (stance.h). */
#include "check.h"
#include "stance.h"

#define NEAR_M 1e-4f

static Stance on_guard(void) {
    const BodyAxes ahead = { { 0.94f, 0, 0.342f }, { 0, 1, 0 }, { -0.342f, 0, 0.94f } };
    const StanceHand hand = { { 0.2f, 0, 0.8f }, { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    return (Stance){ .hips = { 0, 0, 0.80f },
                     .foot = { { { -0.35f, 0.10f, 0 }, 0.5f, 0 }, { { 0.30f, -0.08f, 0 }, 0, 0 } },
                     .sword = { [SIDE_RIGHT] = { { 0.42f, -0.02f, 1.00f }, ahead } },
                     .grip = { 1, 1 },
                     .both = true,
                     .hand = { hand, hand } };
}

static float bone_m(const Skeleton *s, Joint a, Joint b, int32_t side) {
    return vec3_len(vec3_sub(s->joint[a + side], s->joint[b + side]));
}

TEST(both_fists_are_on_the_hilt_and_bones_keep_their_length) {
    const BodyBuild man = body_build_scaled(&HER_BUILD, 1.80f / STATURE_M);
    const BodyBuild *builds[] = { &HER_BUILD, &man };
    for (int32_t i = 0; i < 2; i++) {
        const Stance stance = on_guard();
        Skeleton body = { 0 };
        CHECK_NEAR(stance_pose(&stance, builds[i], &body), 0, 1e-6);
        const KatanaPose *sword = &stance.sword[SIDE_RIGHT];
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const float back_m = side == SIDE_LEFT ? STANCE_LEFT_GRIP_M : STANCE_RIGHT_GRIP_M;
            const Vec3 fist =
                vec3_lerp(body.joint[JOINT_WRIST + side], body.joint[JOINT_HAND + side], 0.5f);
            const Vec3 hilt = vec3_sub(sword->guard, vec3_scale(sword->axes.fwd, back_m));
            CHECK(vec3_len(vec3_sub(fist, hilt)) < NEAR_M);
            CHECK_NEAR(bone_m(&body, JOINT_SHOULDER, JOINT_ELBOW, side), builds[i]->upper_arm_m,
                       NEAR_M);
            CHECK_NEAR(bone_m(&body, JOINT_ELBOW, JOINT_WRIST, side), builds[i]->forearm_m, NEAR_M);
            CHECK_NEAR(bone_m(&body, JOINT_HIP, JOINT_KNEE, side), builds[i]->thigh_m, NEAR_M);
            CHECK_NEAR(bone_m(&body, JOINT_KNEE, JOINT_ANKLE, side), builds[i]->shank_m, NEAR_M);
        }
    }
}

TEST(a_long_step_lifts_the_heel_and_the_ball_stays) {
    Stance stance = on_guard();
    Skeleton body = { 0 };
    stance.foot[SIDE_LEFT].at.x = -0.52f;
    CHECK_NEAR(stance_pose(&stance, &HER_BUILD, &body), 0, 1e-6);
    CHECK(body.joint[JOINT_ANKLE + SIDE_LEFT].z > ANKLE_HEIGHT_M + 0.01f);
    CHECK_NEAR(body.joint[JOINT_BALL + SIDE_LEFT].z, 0, 1e-6);
}

TEST(a_sword_out_of_reach_is_told) {
    Stance stance = on_guard();
    Skeleton body = { 0 };
    stance.sword[SIDE_RIGHT].guard.x = 1.5f;
    CHECK(stance_pose(&stance, &HER_BUILD, &body) > 0.3f);
}
