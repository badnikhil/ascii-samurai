/* Whoever was thrown gets up again: from exactly how he lies to exactly the pose he is given, bones
 * whole, nothing in the ground, no jump. */
#include "rise.h"

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "fall.h"
#include "scene.h"

#define DT_S (1.0f / 60)

static float bone_off_m(const Skeleton *s, const BodyBuild *b);

TEST(from_wherever_he_lies_he_gets_up_into_the_pose_he_is_given) {
    static Scene scene;
    const SceneConfig config = { scene_find("bandits"), { .seed = 7 }, VIEW_TOPDOWN, 16 };
    REQUIRE(scene_init(&scene, &config));
    scene.def->on_key(&scene.sim, 0);
    const Input none = input_neutral();
    scene_step(&scene, &none);
    for (int32_t i = 0; i < 48; i++) {
        const Bandit *man = &scene.sim.bandits.all[i % BANDIT_KINDS];
        const BodyBuild build = bandit_build(man->kind);
        const float way = TAU_F * (float)i / 48, mps = 2.0f + (float)(i % 5);
        Skeleton body = man->body;
        Fall fall;
        fall_throw(&fall, &body, (Vec3){ mps * cosf(way), mps * sinf(way), 2.2f },
                   (Vec3){ (float)(i % 7) - 3, (float)(i % 4) - 1.5f, 1 }, &build, (uint32_t)i);
        for (int32_t step = 0; step < 480 && !fall.rests; step++) {
            fall_step(&fall, &body, 0, DT_S);
        }
        Rise rise;
        const float lasts_s = i % 2 ? 1.2f : 2.0f;
        rise_begin(&rise, &body, &build, 0, NULL, lasts_s);
        /* the pose of the scene, set down where he gets up */
        Skeleton to = man->body;
        const Vec2 place = rise_place(&rise);
        const Vec3 by = { place.x - to.joint[JOINT_PELVIS].x, place.y - to.joint[JOINT_PELVIS].y,
                          0 };
        for (int32_t k = 0; k < JOINT_COUNT; k++) {
            to.joint[k] = vec3_add(to.joint[k], by);
        }
        int32_t fast = 0, deep = 0;
        float jump_m = 0, off_m = 0, low_m = 9, first_m = 0, end_m = 0;
        int32_t steps = 0;
        for (bool rises = true; rises && steps < 300; steps++) {
            rises = rise_step(&rise, &to, &body, DT_S);
            float most_m = 0;
            for (int32_t k = 0; k < JOINT_COUNT; k++) {
                const float way_m = vec3_len(vec3_sub(body.joint[k], body.prev[k]));
                fast = way_m > fmaxf(jump_m, most_m) ? k : fast;
                most_m = fmaxf(most_m, way_m);
                deep = body.joint[k].z < low_m ? k : deep;
                low_m = fminf(low_m, body.joint[k].z);
            }
            jump_m = fmaxf(jump_m, most_m);
            first_m = steps == 0 ? most_m : first_m;
            end_m = most_m;
            off_m = fmaxf(off_m, bone_off_m(&body, &build));
        }
        CHECK_NEAR((float)steps * DT_S, lasts_s, 0.35f * lasts_s);
        CHECK(memcmp(body.joint, to.joint, sizeof to.joint) == 0);
        CHECK(first_m < 0.012f); /* it begins and ends at rest */
        CHECK(end_m < 0.012f);
        CHECK(jump_m < 0.17f); /* 10 m/s, of a finger tip or a toe */
        CHECK(off_m < 0.004f);
        CHECK(low_m > -0.03f);
        if (first_m > 0.012f || jump_m > 0.17f || off_m > 0.004f || low_m < -0.03f) {
            printf("    fall %d: first %.3f, jump %.3f joint %d, bones %.4f, low %.3f joint %d, "
                   "end %.3f\n",
                   i, (double)first_m, (double)jump_m, fast, (double)off_m, (double)low_m, deep,
                   (double)end_m);
        }
    }
    scene_shutdown(&scene);
}

static float bone_off_m(const Skeleton *s, const BodyBuild *b) {
    float off_m = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const struct {
            int32_t from, to;
            float long_m;
        } BONE[] = { { JOINT_SHOULDER + side, JOINT_ELBOW + side, b->upper_arm_m },
                     { JOINT_ELBOW + side, JOINT_WRIST + side, b->forearm_m },
                     { JOINT_HIP + side, JOINT_KNEE + side, b->thigh_m },
                     { JOINT_KNEE + side, JOINT_ANKLE + side, b->shank_m },
                     { JOINT_PELVIS, JOINT_WAIST, b->to_waist_m },
                     { JOINT_WAIST, JOINT_NECK, b->to_neck_m } };
        for (int32_t i = 0; i < 6; i++) {
            const float long_m = vec3_len(vec3_sub(s->joint[BONE[i].from], s->joint[BONE[i].to]));
            off_m = fmaxf(off_m, fabsf(long_m - BONE[i].long_m));
        }
    }
    return off_m;
}
