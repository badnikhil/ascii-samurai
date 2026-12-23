#include "check.h"

#include "skeleton.h"

#define EPS 1e-5f

static void check_vec(Vec3 actual, Vec3 expected);

/* the 3-4-5 triangle: the bend lies 1.8 along the 5 and 2.4 off it */
TEST(limb_bends_where_the_triangle_of_its_bones_does) {
    const Vec3 hip = { 1, 2, 3 }, foot = { 1, 2, -2 };
    Vec3 knee = limb_middle_joint(hip, foot, (LimbLengths){ 3, 4 }, (Vec3){ 0, 7, 0 });
    check_vec(knee, (Vec3){ 1, 2 + 2.4f, 3 - 1.8f });
}

/* the pole need not be square to the limb: only its part across counts */
TEST(limb_bends_to_the_side_of_its_pole) {
    const Vec3 hip = { 0, 0, 0 }, foot = { 0, 0, -5 };
    Vec3 knee = limb_middle_joint(hip, foot, (LimbLengths){ 3, 4 }, (Vec3){ -0.1f, 0, 30 });
    check_vec(knee, (Vec3){ -2.4f, 0, -1.8f });
}

TEST(limb_bones_keep_their_lengths_wherever_the_end_is) {
    const LimbLengths bones = { THIGH_M, SHANK_M };
    const Vec3 hip = { 40, 70, 1 };
    for (int32_t i = 1; i < 60; i++) {
        const float reach_m = (float)i / 60 * (THIGH_M + SHANK_M), turn = (float)i * 1.7f;
        const Vec3 foot = { hip.x + reach_m * 0.6f * cosf(turn),
                            hip.y + reach_m * 0.6f * sinf(turn), hip.z - reach_m * 0.8f };
        const Vec3 knee = limb_middle_joint(hip, foot, bones, (Vec3){ 1, 0.3f, 0 });
        CHECK_NEAR(vec3_len(vec3_sub(knee, hip)), THIGH_M, 1e-4f);
        CHECK_NEAR(vec3_len(vec3_sub(knee, foot)), SHANK_M, 1e-4f);
    }
}

TEST(limb_out_of_reach_is_straight) {
    Vec3 knee = limb_middle_joint((Vec3){ 0, 0, 0 }, (Vec3){ 10, 0, 0 }, (LimbLengths){ 3, 4 },
                                  (Vec3){ 0, 0, 1 });
    check_vec(knee, (Vec3){ 3, 0, 0 });
}

/* heading north and level: forward is north, left is west */
TEST(axes_of_someone_upright_follow_the_heading) {
    BodyAxes axes = body_axes((Vec3){ 0, 0, 5 }, PI_F / 2, 0);
    check_vec(axes.fwd, (Vec3){ 0, 1, 0 });
    check_vec(axes.left, (Vec3){ -1, 0, 0 });
    check_vec(axes.up, (Vec3){ 0, 0, 1 });
}

TEST(positive_roll_lifts_the_left_side) {
    BodyAxes axes = body_axes((Vec3){ 0, 0, 1 }, 0, PI_F / 6);
    check_vec(axes.left, (Vec3){ 0, sqrtf(3) / 2, 0.5f });
    check_vec(axes.up, (Vec3){ 0, -0.5f, sqrtf(3) / 2 });
    check_vec(axes.fwd, (Vec3){ 1, 0, 0 });
}

TEST(axes_of_someone_leaning_stay_square) {
    BodyAxes axes = body_axes((Vec3){ 0.3f, -0.2f, 1 }, 0.8f, 0.2f);
    CHECK_NEAR(vec3_dot(axes.fwd, axes.left), 0, EPS);
    CHECK_NEAR(vec3_dot(axes.left, axes.up), 0, EPS);
    check_vec(vec3_cross(axes.left, axes.up), axes.fwd);
    CHECK_NEAR(vec3_len(axes.up), 1, EPS);
}

/* turned from east to north in a step: half way through it she looks north-east */
TEST(head_turns_between_two_steps) {
    Skeleton body = { .head = body_axes((Vec3){ 0, 0, 1 }, 0, 0) };
    skeleton_begin_step(&body);
    body.head = body_axes((Vec3){ 0, 0, 1 }, PI_F / 2, 0);
    check_vec(skeleton_head_at(&body, 0.5f).fwd, (Vec3){ sqrtf(0.5f), sqrtf(0.5f), 0 });
    check_vec(skeleton_head_at(&body, 0).fwd, (Vec3){ 1, 0, 0 });
}

/* Winter's thigh is 0.100 of the body with its centre at 0.433 of its length, the shank 0.0465
 * at 0.433: a knee moved by 1 m moves the whole by 0.100 * 0.433 + 0.0465 * 0.567 */
TEST(com_moves_by_the_share_of_the_part_that_moves) {
    Skeleton body = { 0 };
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        body.joint[i] = (Vec3){ 4, 5, 6 };
    }
    check_vec(skeleton_com(&body), (Vec3){ 4, 5, 6 });
    body.joint[joint_of(JOINT_KNEE, SIDE_RIGHT)].y += 1;
    check_vec(skeleton_com(&body), (Vec3){ 4, 5 + 0.0696655f, 6 });
}

static void check_vec(Vec3 actual, Vec3 expected) {
    CHECK_NEAR(actual.x, expected.x, EPS);
    CHECK_NEAR(actual.y, expected.y, EPS);
    CHECK_NEAR(actual.z, expected.z, EPS);
}
