/* The movement of a file on our people: whose joints are whose, bones as long as theirs, feet that
 * stand, fists on the hilt. The file is our own (tools/practice_clip.py): a cut from above. */
#include "clip_actor.h"
#include "clip_join.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bandits.h"
#include "check.h"
#include "stance.h"

#define PRACTICE "assets/moves/practice_cut.bvh"
#define STEP_S (1.0f / 240)
#define PLACE_M 32.0f

typedef struct {
    Clip clip;
    Terrain ground;
    BodyBuild build[2]; /* hers and that of the long-haired man */
} Moves;
static bool moves_setup(Moves *fixture);
static void moves_teardown(Moves *fixture);
FIXTURE(Moves, moves_setup, moves_teardown);

static bool moves_setup(Moves *fixture) {
    fixture->build[0] = HER_BUILD;
    fixture->build[1] = bandit_build(BANDIT_THROWER);
    return clip_load(&fixture->clip, PRACTICE) && terrain_init(&fixture->ground, 64, 64);
}

static void moves_teardown(Moves *fixture) {
    clip_free(&fixture->clip);
    terrain_shutdown(&fixture->ground);
}

static float apart_m(const Skeleton *body, int32_t a, int32_t b) {
    return vec3_len(vec3_sub(body->joint[a], body->joint[b]));
}

static void pose_at(const Moves *moves, int32_t who, float time_s, float heading_rad,
                    Skeleton *body, KatanaPose *sword) {
    ClipActor actor;
    clip_actor_begin(&actor, &moves->build[who], &moves->clip, 0, (Vec2){ PLACE_M, PLACE_M },
                     heading_rad);
    clip_actor_step(&actor, time_s);
    clip_actor_pose(&actor, &moves->ground, body, sword);
}

TEST_F(Moves, bones_are_as_long_as_the_build_says) {
    for (int32_t who = 0; who < 2; who++) {
        const BodyBuild *build = &fixture->build[who];
        for (float t = 0; t < clip_long_s(&fixture->clip); t += STEP_S) {
            Skeleton body;
            KatanaPose sword;
            pose_at(fixture, who, t, 0.7f, &body, &sword);
            CHECK_NEAR(apart_m(&body, JOINT_PELVIS, JOINT_WAIST), build->to_waist_m, 1e-4f);
            CHECK_NEAR(apart_m(&body, JOINT_WAIST, JOINT_NECK), build->to_neck_m, 1e-4f);
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                CHECK_NEAR(apart_m(&body, JOINT_HIP + side, JOINT_KNEE + side), build->thigh_m,
                           2e-3f);
                CHECK_NEAR(apart_m(&body, JOINT_KNEE + side, JOINT_ANKLE + side), build->shank_m,
                           2e-3f);
                CHECK_NEAR(apart_m(&body, JOINT_SHOULDER + side, JOINT_ELBOW + side),
                           build->upper_arm_m, 2e-3f);
                CHECK_NEAR(apart_m(&body, JOINT_ELBOW + side, JOINT_WRIST + side), build->forearm_m,
                           1e-4f);
            }
        }
    }
}

TEST_F(Moves, he_faces_and_goes_where_he_is_sent) {
    for (float heading = -3; heading < 3; heading += 1) {
        Skeleton begins, ends;
        KatanaPose sword;
        pose_at(fixture, 0, 0, heading, &begins, &sword);
        pose_at(fixture, 0, clip_long_s(&fixture->clip), heading, &ends, &sword);
        CHECK_NEAR(remainderf(atan2f(begins.pelvis.fwd.y, begins.pelvis.fwd.x) - heading, TAU_F), 0,
                   1e-3f);
        CHECK_NEAR(begins.joint[JOINT_PELVIS].x, PLACE_M, 1e-3f);
        CHECK(begins.joint[JOINT_HEAD].z > 1.2f);
        /* the script lets him go half a metre ahead, and his head looks there */
        const Vec3 way = vec3_sub(ends.joint[JOINT_PELVIS], begins.joint[JOINT_PELVIS]);
        CHECK(vec3_len(way) > 0.35f && vec3_len(way) < 0.65f);
        CHECK(vec3_dot(begins.head.fwd, begins.pelvis.fwd) > 0.9f);
        CHECK(vec3_dot(vec3_norm(way), begins.pelvis.fwd) > 0.9f);
        CHECK(begins.joint[JOINT_BALL + SIDE_RIGHT].z < 0.01f);
        /* the right foot stands before the left one */
        CHECK(vec3_dot(vec3_sub(begins.joint[JOINT_BALL + SIDE_RIGHT],
                                begins.joint[JOINT_BALL + SIDE_LEFT]),
                       begins.pelvis.fwd) > 0.2f);
    }
}

TEST_F(Moves, a_foot_that_stands_does_not_move) {
    for (int32_t who = 0; who < 2; who++) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            Vec3 was = { 0, 0, 0 };
            float still_s = 0, slid_m = 0;
            for (float t = 0; t < clip_long_s(&fixture->clip); t += STEP_S) {
                Skeleton body;
                KatanaPose sword;
                pose_at(fixture, who, t, 0.3f, &body, &sword);
                const Vec3 ball = body.joint[JOINT_BALL + side];
                CHECK(ball.z > -1e-4f && body.joint[JOINT_TOE + side].z > -1e-4f);
                const float way_m = vec3_len(vec3_sub(ball, was));
                if (t > 0 && way_m < 0.10f * STEP_S) { /* slower than 10 cm/s: it stands */
                    still_s += STEP_S;
                    slid_m += way_m;
                }
                was = ball;
            }
            CHECK(still_s > 1.8f); /* of 2.6 */
            CHECK(slid_m < 0.004f);
        }
    }
}

TEST_F(Moves, both_fists_stay_on_the_hilt_and_the_blade_goes_from_the_left_to_the_right) {
    for (int32_t who = 0; who < 2; who++) {
        for (float t = 0; t < clip_long_s(&fixture->clip); t += STEP_S) {
            Skeleton body;
            KatanaPose sword;
            pose_at(fixture, who, t, 0, &body, &sword);
            static const float BACK_M[SIDE_COUNT] = { STANCE_LEFT_GRIP_M, STANCE_RIGHT_GRIP_M };
            for (int32_t side = 0; side < SIDE_COUNT; side++) {
                const Vec3 fist =
                    vec3_lerp(body.joint[JOINT_WRIST + side], body.joint[JOINT_HAND + side], 0.5f);
                const Vec3 on = vec3_sub(sword.guard, vec3_scale(sword.axes.fwd, BACK_M[side]));
                CHECK(vec3_len(vec3_sub(fist, on)) < 0.012f);
            }
        }
    }
}

TEST_F(Moves, the_cut_comes_down_from_above_fast_and_with_its_edge_first) {
    const float at_s = clip_fastest_s(&fixture->clip, 0, clip_long_s(&fixture->clip));
    CHECK_NEAR(at_s, 0.85f, 0.08f);
    Skeleton body;
    KatanaPose high, now, next;
    pose_at(fixture, 0, 0.70f, 0, &body, &high);
    CHECK(high.guard.z > body.joint[JOINT_HEAD].z);
    CHECK(high.axes.fwd.x < 0); /* the point behind him */
    pose_at(fixture, 0, at_s, 0, &body, &now);
    pose_at(fixture, 0, at_s + STEP_S, 0, &body, &next);
    const Vec3 mps = vec3_scale(vec3_sub(katana_tip(&next), katana_tip(&now)), 1 / STEP_S);
    CHECK(vec3_len(mps) > 12 && vec3_len(mps) < 45);
    CHECK(vec3_dot(vec3_norm(mps), now.axes.up) > 0.9f);
}

TEST_F(Moves, nothing_jumps_while_he_goes_over_to_another_clip) {
    ClipActor actor;
    Skeleton body, was;
    KatanaPose sword, sword_was;
    clip_actor_begin(&actor, &fixture->build[1], &fixture->clip, 1.6f, (Vec2){ PLACE_M, PLACE_M },
                     2);
    clip_actor_pose(&actor, &fixture->ground, &was, &sword_was);
    for (int32_t i = 0; i < 260; i++) /* till before the cut */ {
        if (i == 120) {
            clip_actor_go_on(&actor, &fixture->clip, 0, 0.25f);
        }
        clip_actor_step(&actor, STEP_S);
        clip_actor_pose(&actor, &fixture->ground, &body, &sword);
        for (int32_t k = 0; k < JOINT_COUNT; k++) {
            CHECK(vec3_len(vec3_sub(body.joint[k], was.joint[k])) < 6 * STEP_S);
        }
        CHECK(vec3_len(vec3_sub(katana_tip(&sword), katana_tip(&sword_was))) < 15 * STEP_S);
        was = body;
        sword_was = sword;
    }
}

TEST(joints_are_known_by_the_names_that_others_give_them) {
    static const char *const LEFT[][8] = {
        { "LeftUpLeg", "LeftLeg", "LeftFoot", "LeftToe", "LeftShoulder", "LeftArm", "LeftForeArm",
          "LeftHand" },
        { "mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:LeftToeBase",
          "mixamorig:LeftShoulder", "mixamorig:LeftArm", "mixamorig:LeftForeArm",
          "mixamorig:LeftHand" },
        { "UpperLeg_L", "LowerLeg_L", "Foot_L", "Toes_L", "Shoulder_L", "UpperArm_L", "LowerArm_L",
          "Hand_L" },
        { "LeftHip", "LeftKnee", "LeftAnkle", "LeftToe", "LeftCollar", "LeftShoulder", "LeftElbow",
          "LeftWrist" },
    };
    for (size_t kind = 0; kind < sizeof LEFT / sizeof LEFT[0]; kind++) {
        char text[4096] = "HIERARCHY ROOT Hips { OFFSET 0 0 1 CHANNELS 1 Xrotation JOINT Neck { "
                          "OFFSET 0 0 0.5 JOINT Head { OFFSET 0 0 0.1 } } ";
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const float y = side_sign(side) * 0.1f;
            for (int32_t i = 0; i < 8; i++) {
                char name[64], line[160];
                snprintf(name, sizeof name, "%s", LEFT[kind][i]);
                char *left = strstr(name, "Left");
                if (side == SIDE_RIGHT && left) {
                    snprintf(name, sizeof name, "%.*sRight%s", (int)(left - name),
                             "mixamorig:", LEFT[kind][i] + (left - name) + 4);
                } else if (side == SIDE_RIGHT) {
                    name[strlen(name) - 1] = 'R';
                }
                const bool begins = i == 0 || i == 4;
                snprintf(line, sizeof line, "JOINT %s { OFFSET %g %g %g ", name, i == 3 ? 0.1 : 0.0,
                         begins ? (double)y : 0.0,
                         i == 4   ? 0.45
                         : begins ? 0.0
                         : i == 3 ? -0.05
                                  : -0.45);
                strcat(text, line);
                if (i == 3 || i == 7) {
                    strcat(text, "} } } } ");
                }
            }
        }
        strcat(text, "} MOTION Frames: 2 Frame Time: 0.01 0 0");
        Bvh bvh;
        const char *wrong = bvh_parse(&bvh, text, strlen(text));
        CHECK(wrong == NULL);
        Clip clip;
        wrong = clip_make(&clip, &bvh);
        CHECK(wrong == NULL);
        if (!wrong) {
            const Vec3 *at = clip.frame[0].at;
            CHECK_NEAR(at[CLIP_KNEE].z, 0.5f, 1e-3f); /* half a leg */
            CHECK_NEAR(at[CLIP_WRIST].z - at[CLIP_SHOULDER].z, -1.0f, 1e-3f);
            CHECK(at[CLIP_ELBOW + SIDE_LEFT].y > 0 && at[CLIP_ELBOW + SIDE_RIGHT].y < 0);
        }
        clip_free(&clip);
        bvh_free(&bvh);
    }
}

TEST(a_file_without_a_joint_we_need_is_refused) {
    static const char TEXT[] = "HIERARCHY ROOT Hips { OFFSET 0 0 0 CHANNELS 1 Xrotation JOINT "
                               "LeftUpLeg { OFFSET 0 0 0 } } MOTION Frames: 2 Frame Time: 0.01 0 0";
    Bvh bvh;
    REQUIRE(bvh_parse(&bvh, TEXT, strlen(TEXT)) == NULL);
    Clip clip;
    CHECK(clip_make(&clip, &bvh) != NULL);
    CHECK(clip.frame == NULL);
    bvh_free(&bvh);
}

TEST(hurried_clip_is_at_its_moment_in_time_and_never_jumps_or_turns_back) {
    const ClipPace pace = {
        .clip_s = 0.7f, .meets_s = 0.34f, .fast = 3, .slow = 0.25f, .hurries_s = 0.24f
    };
    const float dt_s = 1 / 240.0f;
    CHECK_NEAR(clip_pace_time(&pace, pace.meets_s), pace.clip_s, 1e-5f);
    float before = pace.slow;
    for (float t = 0; t < 1; t += dt_s) {
        const float now = (clip_pace_time(&pace, t + dt_s) - clip_pace_time(&pace, t)) / dt_s;
        CHECK(now > 0.2f && now < 3.05f);
        CHECK(fabsf(now - before) < 0.3f);
        before = now;
    }
}
