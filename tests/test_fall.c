/* The fall: from every pose of the scene bandits, whatever pushes him, he ends lying still, whole
 * and above the ground. */
#include "fall.h"

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "scene.h"

#define POSES 5
#define PUSHES 5
#define LONG_S 6.0f

typedef struct {
    Scene scene;
} Men;
static bool men_setup(Men *fixture);
static void men_teardown(Men *fixture);
FIXTURE(Men, men_setup, men_teardown);

static const Vec3 PUSH[PUSHES] = {
    { 0, 0, 0 }, { 0, -1.8f, 0 }, { 0, 2.2f, 0.4f }, { 1.6f, -0.4f, 0 }, { -3.0f, -3.0f, 0.5f }
};

static void take_pose(Men *men, int32_t pose);
static float bone_off_m(const Skeleton *s, const BodyBuild *b);
static float lowest_m(const Skeleton *s);

TEST_F(Men, he_ends_lying_still_whole_and_above_the_ground) {
    for (int32_t pose = 0; pose < POSES; pose++) {
        take_pose(fixture, pose);
        for (int32_t i = 0; i < BANDIT_KINDS * PUSHES; i++) {
            const Bandit *man = &fixture->scene.sim.bandits.all[i % BANDIT_KINDS];
            const BodyBuild build = bandit_build(man->kind);
            const float ground_m = terrain_height(&fixture->scene.sim.terrain, 64, 64);
            Skeleton body = man->body;
            Fall fall;
            fall_begin(&fall, &body, PUSH[i / BANDIT_KINDS], &build, (uint32_t)i);
            float off_m = 0, low_m = 1, jump_m = 0, turned = 1;
            float neck_low_m = 9, rises_m = 0;
            for (int32_t step = 0; step < (int32_t)(LONG_S * 60); step++) {
                fall_step(&fall, &body, ground_m, 1.0f / 60);
                off_m = fmaxf(off_m, bone_off_m(&body, &build));
                low_m = fminf(low_m, lowest_m(&body) - ground_m);
                turned = fminf(turned, vec3_dot(body.pelvis.left, body.chest.left));
                const float neck_m = step > 20 ? body.joint[JOINT_NECK].z : 9;
                neck_low_m = fminf(neck_low_m, neck_m);
                rises_m = fmaxf(rises_m, neck_m < 9 ? neck_m - neck_low_m : 0);
                for (int32_t k = 0; k < JOINT_COUNT; k++) {
                    jump_m = fmaxf(jump_m, vec3_len(vec3_sub(body.joint[k], body.prev[k])));
                }
            }
            CHECK(fall.rests);
            CHECK(fall.age_s < 0.95f * LONG_S); /* still, not stopped */
            CHECK(memcmp(body.joint, body.prev, sizeof body.joint) == 0);
            CHECK(off_m < 0.0005f);
            CHECK(low_m > -0.02f);
            CHECK(rises_m < 0.15f); /* he does not get up again */
            CHECK(turned > -0.2f);  /* the hips against the breast: about 100 degrees */
            CHECK(jump_m < 0.22f);  /* 13 m/s: no limb flies off */
            CHECK(body.joint[JOINT_PELVIS].z - ground_m < 0.30f);
            CHECK(body.joint[JOINT_HEAD].z - ground_m < 0.45f);
        }
    }
}

TEST_F(Men, a_fall_is_the_same_at_60_and_at_960_steps_a_second) {
    take_pose(fixture, 1);
    const Bandit *man = &fixture->scene.sim.bandits.all[BANDIT_HEAVY];
    const BodyBuild build = bandit_build(man->kind);
    Skeleton slow = man->body, fast = man->body;
    Fall a, b;
    fall_begin(&a, &slow, PUSH[1], &build, 4);
    fall_begin(&b, &fast, PUSH[1], &build, 4);
    float apart_m = 0;
    for (int32_t step = 0; step < 180; step++) {
        fall_step(&a, &slow, 0, 1.0f / 60);
        for (int32_t i = 0; i < 16; i++) {
            fall_step(&b, &fast, 0, 1.0f / 960);
        }
        for (int32_t k = 0; k < JOINT_COUNT; k++) {
            apart_m = fmaxf(apart_m, vec3_len(vec3_sub(slow.joint[k], fast.joint[k])));
        }
    }
    CHECK(apart_m < 0.03f); /* at most one small step apart */
}

/* of the joints that are the same */
static float farthest_apart_m(const Skeleton *a, const Skeleton *b) {
    float apart_m = 0;
    for (int32_t k = 0; k < JOINT_COUNT; k++) {
        apart_m = fmaxf(apart_m, vec3_len(vec3_sub(a->joint[k], b->joint[k])));
    }
    return apart_m;
}

TEST_F(Men, his_hips_go_down_before_his_head_and_three_men_fall_differently) {
    Skeleton lies[BANDIT_KINDS];
    take_pose(fixture, 0);
    for (int32_t i = 0; i < BANDIT_KINDS; i++) {
        const Bandit *man = &fixture->scene.sim.bandits.all[BANDIT_THROWER];
        const BodyBuild build = bandit_build(man->kind);
        Skeleton body = man->body;
        Fall fall;
        fall_begin(&fall, &body, (Vec3){ 0, 0, 0 }, &build, (uint32_t)i);
        for (int32_t step = 0; step < 24; step++) {
            fall_step(&fall, &body, 0, 1.0f / 60);
        }
        const Vec3 *now = body.joint, *then = man->body.joint;
        const float hips_m = then[JOINT_PELVIS].z - now[JOINT_PELVIS].z;
        CHECK(hips_m > 0.10f);
        const Vec3 trunk = vec3_sub(now[JOINT_NECK], now[JOINT_PELVIS]);
        CHECK(trunk.z > 0.6f * vec3_len(trunk)); /* the knees gave, the back is still up */
        for (int32_t step = 0; step < 300; step++) {
            fall_step(&fall, &body, 0, 1.0f / 60);
        }
        lies[i] = body;
    }
    CHECK(farthest_apart_m(&lies[0], &lies[1]) > 0.30f);
    CHECK(farthest_apart_m(&lies[1], &lies[2]) > 0.30f);
    CHECK(farthest_apart_m(&lies[0], &lies[2]) > 0.30f);
}

TEST_F(Men, one_who_is_thrown_flies_lands_slides_and_lies_still) {
    take_pose(fixture, 1);
    for (int32_t i = 0; i < 24; i++) {
        const Bandit *man = &fixture->scene.sim.bandits.all[i % BANDIT_KINDS];
        const BodyBuild build = bandit_build(man->kind);
        const float way = TAU_F * (float)(i / 3) / 8, mps = 3.0f + 1.0f * (float)(i % 4);
        const Vec3 go = { mps * cosf(way), mps * sinf(way), 2.6f };
        const Vec3 turn = { -1.5f * sinf(way), 1.5f * cosf(way), 0.8f }; /* over backwards */
        Skeleton body = man->body;
        const Vec3 from = body.joint[JOINT_PELVIS];
        Fall fall;
        fall_throw(&fall, &body, go, turn, &build, (uint32_t)i);
        float high_m = 0, jump_m = 0, low_m = 9, off_m = 0, flew_s = 0;
        for (int32_t step = 0; step < 480; step++) {
            fall_step(&fall, &body, 0, 1.0f / 60);
            flew_s += fall.flies ? 1.0f / 60 : 0;
            high_m = fmaxf(high_m, body.joint[JOINT_PELVIS].z - from.z);
            low_m = fminf(low_m, lowest_m(&body));
            off_m = fmaxf(off_m, bone_off_m(&body, &build));
            for (int32_t k = 0; k < JOINT_COUNT; k++) {
                jump_m = fmaxf(jump_m, vec3_len(vec3_sub(body.joint[k], body.prev[k])));
            }
        }
        const Vec3 went = vec3_sub(body.joint[JOINT_PELVIS], from);
        const float far_m = went.x * cosf(way) + went.y * sinf(way);
        printf("    %.0f m/s: flew %.2f s, %.1f m, up %.2f, lies after %.1f s\n", (double)mps,
               (double)flew_s, (double)far_m, (double)high_m, (double)fall.age_s);
        CHECK(flew_s > 0.4f && flew_s < 1.3f);
        CHECK(far_m > 0.5f * mps && far_m < 1.4f * mps);
        CHECK(high_m > 0.2f && high_m < 0.6f);
        CHECK(low_m > -0.02f);
        CHECK(off_m < 0.0005f);
        CHECK(jump_m < 0.30f);
        CHECK(fall.rests && fall.landed_s < 4);
        CHECK(memcmp(body.joint, body.prev, sizeof body.joint) == 0);
        CHECK(body.joint[JOINT_NECK].z < 0.4f && body.joint[JOINT_PELVIS].z < 0.3f);
    }
}

static bool men_setup(Men *fixture) {
    const SceneConfig config = { scene_find("bandits"), { .seed = 7 }, VIEW_TOPDOWN, 16 };
    return scene_init(&fixture->scene, &config);
}

static void men_teardown(Men *fixture) {
    scene_shutdown(&fixture->scene);
}

/* 0: as the scene begins, then by its keys */
static void take_pose(Men *men, int32_t pose) {
    if (pose > 0) {
        men->scene.def->on_key(&men->scene.sim, pose - 1);
    }
}

static float bone_off_m(const Skeleton *s, const BodyBuild *b) {
    const struct {
        Joint a, b;
        float long_m;
    } BONE[] = { { JOINT_SHOULDER, JOINT_ELBOW, b->upper_arm_m },
                 { JOINT_ELBOW, JOINT_WRIST, b->forearm_m },
                 { JOINT_HIP, JOINT_KNEE, b->thigh_m },
                 { JOINT_KNEE, JOINT_ANKLE, b->shank_m } };
    float off_m = 0;
    for (int32_t i = 0; i < 8; i++) {
        const Vec3 way = vec3_sub(s->joint[BONE[i / 2].a + i % 2], s->joint[BONE[i / 2].b + i % 2]);
        off_m = fmaxf(off_m, fabsf(vec3_len(way) - BONE[i / 2].long_m));
    }
    return off_m;
}

static float lowest_m(const Skeleton *s) {
    float low_m = s->joint[0].z;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        low_m = fminf(low_m, s->joint[i].z);
    }
    return low_m;
}

/* Three men thrown to the ground on the bank of the river, 400 m from the corner of the land, slid
 * on for 5 s and gained speed: a float knew no way as short as that by which the ground holds them.
 */
TEST_F(Men, who_lies_and_is_not_touched_comes_to_rest_and_stays) {
    static const float FROM_CORNER_M[3] = { 8, 64, 414 };
    take_pose(fixture, 1);
    float late_m = 0;
    for (int32_t i = 0; i < 72; i++) {
        const Bandit *man = &fixture->scene.sim.bandits.all[i % BANDIT_KINDS];
        const BodyBuild build = bandit_build(man->kind);
        const float slope = i % 2 ? 0.06f : 0, at_m = FROM_CORNER_M[i / 24];
        const float way = TAU_F * (float)i / 24, mps = 3 + 0.1f * (float)(i % 25);
        const Vec3 go = { mps * cosf(way), mps * sinf(way), 3.8f };
        const Vec3 turn = { 1.5f * sinf(way), -1.5f * cosf(way), (float)(i % 5) - 2 };
        Skeleton body = man->body;
        for (int32_t k = 0; k < JOINT_COUNT; k++) {
            body.joint[k].x += at_m - 64;
            body.joint[k].y += at_m - 64;
        }
        const float from_m = body.joint[JOINT_PELVIS].x;
        Fall fall;
        fall_throw(&fall, &body, go, turn, &build, (uint32_t)i);
        for (int32_t step = 0; step < 600; step++) {
            fall_step(&fall, &body, slope * (body.joint[JOINT_PELVIS].x - from_m), 1.0f / 60);
            const Vec3 went = vec3_sub(body.joint[JOINT_WAIST], body.prev[JOINT_WAIST]);
            late_m += fall.landed_s > 1.2f ? hypotf(went.x, went.y) / 72 : 0;
        }
        CHECK(fall.rests && fall.landed_s < 4);
    }
    printf("later than 1.2 s after they landed they go on by %.3f m, on average\n", (double)late_m);
    CHECK(late_m < 0.05f);
}
