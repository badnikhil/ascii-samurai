/* deer_gait: the order of the feet in each gait, hooves that stay where they were put down, bones
 * that keep their length, and a mouth that reaches the grass */
#include "deer_gait.h"

#include "check.h"
#include "clock.h"
#include "fnv.h"

#define SHOULDER_M 0.8f
#define SETTLES (3 * SIM_HZ)
#define WATCHED (4 * SIM_HZ)
#define DOWNS_MAX 256

typedef struct {
    Terrain land;
    DeerGait gait;
    DeerMotion motion;
    DeerBearing bearing;
    int32_t downs[DOWNS_MAX], down_steps[DOWNS_MAX], down_count; /* which hoof, when */
    int32_t step, all_up_steps, planted_steps[HOOF_COUNT];
    float slid_m, worst_bone, gives_m;
} Paddock;

static bool paddock_setup(Paddock *fixture) {
    if (!terrain_init(&fixture->land, 128, 64)) {
        return false;
    }
    fixture->motion = (DeerMotion){ .pos = { 20, 32, 0 }, .grounded = true };
    fixture->bearing = (DeerBearing){ .neck_rad = 0.5f, .nose_rad = -0.5f, .quick = 1 };
    return true;
}
static void paddock_teardown(Paddock *fixture) {
    terrain_shutdown(&fixture->land);
}
FIXTURE(Paddock, paddock_setup, paddock_teardown)

static void step(Paddock *p) {
    DeerMotion *m = &p->motion;
    m->pos.x += m->vel.x * SIM_DT_S;
    if (m->pos.x > 110) { /* round to the start of the same level ground */
        for (int32_t i = 0; i < HOOF_COUNT; i++) {
            p->gait.hoof[i].at.x -= 80;
            p->gait.hoof[i].from.x -= 80;
        }
        m->pos.x -= 80;
    }
    m->pos.z = terrain_height(&p->land, m->pos.x, m->pos.y);
    deer_gait_step(&p->gait, m, &p->bearing, &p->land, SIM_DT_S);
    p->step++;
}

static float bone_error(const Paddock *p, int32_t hoof, LegJoint upper, float part) {
    const Vec3 *at = &p->gait.pose.at[deer_leg_joint(hoof, upper)];
    return fabsf(vec3_len(vec3_sub(at[1], at[0])) / (part * SHOULDER_M) - 1);
}

static void watch(Paddock *p) {
    DeerHoof before[HOOF_COUNT];
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        before[i] = p->gait.hoof[i];
    }
    const float x = p->motion.pos.x;
    step(p);
    bool any_down = false;
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        const DeerHoof *hoof = &p->gait.hoof[i];
        any_down = any_down || hoof->planted;
        p->planted_steps[i] += hoof->planted;
        if (hoof->planted && !before[i].planted && p->down_count < DOWNS_MAX) {
            p->downs[p->down_count] = i;
            p->down_steps[p->down_count++] = p->step;
        }
        if (hoof->planted && before[i].planted && p->motion.pos.x > x) {
            p->slid_m = fmaxf(p->slid_m, vec3_len(vec3_sub(hoof->at, before[i].at)));
        }
        if (!hoof_is_fore(i)) { /* the cannon and the shank of the hind leg */
            p->worst_bone = fmaxf(p->worst_bone, bone_error(p, i, LEG_LOWER, 0.27f));
            p->worst_bone = fmaxf(p->worst_bone, bone_error(p, i, LEG_UPPER, 0.28f));
        } else {
            p->worst_bone = fmaxf(p->worst_bone, bone_error(p, i, LEG_LOWER, 0.225f));
        }
    }
    for (int32_t i = 0; i < 2; i++) { /* how far the hips leave the middle of the haunch */
        const Vec3 hip = p->gait.pose.at[deer_leg_joint(2 * i, LEG_ROOT)];
        const Vec3 off = vec3_sub(hip, p->gait.pose.at[DEER_HIPS]);
        p->gives_m = fmaxf(p->gives_m, fabsf(off.x));
    }
    p->all_up_steps += !any_down;
}

static void go(Paddock *p, float mps) {
    p->motion.vel.x = mps;
    deer_gait_stand(&p->gait, SHOULDER_M, &p->motion, &p->land);
    for (int32_t i = 0; i < SETTLES; i++) {
        step(p);
    }
    for (int32_t i = 0; i < WATCHED; i++) {
        watch(p);
    }
}

/* how long after one hoof the other comes down, as a share of the stride */
static float lag(const Paddock *p, int32_t first, int32_t then) {
    int32_t starts[2] = { 0, 0 }, met = 0, after = 0;
    for (int32_t i = 0; i < p->down_count && met < 2; i++) {
        if (p->downs[i] == first) {
            starts[met++] = p->down_steps[i];
        }
    }
    for (int32_t i = p->down_count - 1; i >= 0; i--) {
        if (p->downs[i] == then && p->down_steps[i] >= starts[0]) {
            after = p->down_steps[i];
        }
    }
    return met < 2 ? -1 : (float)(after - starts[0]) / (float)(starts[1] - starts[0]);
}

TEST_F(Paddock, walks_left_hind_left_fore_right_hind_right_fore) {
    go(fixture, 1);
    CHECK_INT(fixture->gait.pace, DEER_WALK);
    REQUIRE(fixture->down_count > 8);
    for (int32_t i = 1; i < fixture->down_count; i++) {
        CHECK_INT(fixture->downs[i], (fixture->downs[i - 1] + 1) % HOOF_COUNT);
    }
    CHECK_INT(fixture->all_up_steps, 0);
    CHECK_NEAR(lag(fixture, HOOF_LEFT_HIND, HOOF_LEFT_FORE), 0.25, 0.04);
}

TEST_F(Paddock, trots_with_the_two_across_from_each_other_together) {
    go(fixture, 3);
    CHECK_INT(fixture->gait.pace, DEER_TROT);
    CHECK_NEAR(lag(fixture, HOOF_LEFT_HIND, HOOF_RIGHT_FORE), 0, 0.04);
    CHECK_NEAR(lag(fixture, HOOF_LEFT_HIND, HOOF_RIGHT_HIND), 0.5, 0.05);
    CHECK_NEAR(lag(fixture, HOOF_LEFT_HIND, HOOF_LEFT_FORE), 0.5, 0.05);
}

TEST_F(Paddock, gallops_off_both_hind_feet_onto_both_fore_feet_and_flies_in_between) {
    go(fixture, 10);
    CHECK_INT(fixture->gait.pace, DEER_GALLOP);
    CHECK_NEAR(lag(fixture, HOOF_LEFT_HIND, HOOF_RIGHT_HIND), 0.12, 0.05);
    CHECK_NEAR(lag(fixture, HOOF_LEFT_HIND, HOOF_RIGHT_FORE), 0.50, 0.05);
    CHECK_NEAR(lag(fixture, HOOF_LEFT_HIND, HOOF_LEFT_FORE), 0.62, 0.05);
    CHECK(fixture->all_up_steps > WATCHED / 5);
}

TEST_F(Paddock, a_hoof_that_is_down_stays_where_it_is_and_no_bone_is_stretched) {
    static const float SPEEDS_MPS[] = { 0.4f, 1, 1.8f, 3, 5, 8, 11 };
    for (int32_t i = 0; i < 7; i++) {
        fixture->slid_m = fixture->worst_bone = fixture->gives_m = 0;
        go(fixture, SPEEDS_MPS[i]);
        CHECK_NEAR(fixture->slid_m, 0, 1e-6);
        CHECK_NEAR(fixture->worst_bone, 0, 1e-3);
        CHECK(fixture->gives_m < 0.2f * SHOULDER_M);
    }
}

/* 2.4 F^0.34 legs of 0.8 of the height: worked out for 1 m/s, F = 0.159 */
TEST(strides_grow_with_the_speed) {
    CHECK_REL(deer_stride_m(0.8f, 1), 0.64 * 2.4 * 0.5353, 1e-2);
    CHECK(deer_stride_m(0.8f, 10) > 3 && deer_stride_m(0.8f, 10) < 6);
    CHECK_INT(deer_pace_at(0.8f, 1, DEER_WALK), DEER_WALK);
    CHECK_INT(deer_pace_at(0.8f, 1.77f, DEER_WALK), DEER_WALK); /* and stays in the gait it has */
    CHECK_INT(deer_pace_at(0.8f, 1.77f, DEER_TROT), DEER_TROT);
}

TEST_F(Paddock, its_mouth_reaches_the_grass_also_on_a_slope) {
    terrain_add_hill(&fixture->land, (Vec2){ 28, 32 }, 3, 12);
    static const float HEADINGS[] = { 0, 1.5f, 3.1f };
    fixture->bearing.grazes = true;
    for (int32_t i = 0; i < 3; i++) {
        fixture->motion.heading_rad = HEADINGS[i];
        go(fixture, 0);
        const Vec3 nose = fixture->gait.pose.at[DEER_NOSE];
        CHECK_NEAR(nose.z - terrain_height(&fixture->land, nose.x, nose.y), 0.05, 0.09);
    }
}

TEST_F(Paddock, stands_with_all_hooves_under_it_after_a_run) {
    go(fixture, 8);
    fixture->motion.vel.x = 0;
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        step(fixture);
    }
    for (int32_t i = 0; i < HOOF_COUNT; i++) {
        CHECK(fixture->gait.hoof[i].planted);
        const float ahead_m = fixture->gait.hoof[i].at.x - fixture->motion.pos.x;
        CHECK_NEAR(ahead_m, hoof_is_fore(i) ? 0.296 : -0.336, 0.09);
    }
}
