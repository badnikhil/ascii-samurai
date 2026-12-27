/* hero_gait_fixture: what the tests of hero_gait share: test_hero_gait.c, test_hero_gait_changes.c.
 */
#ifndef HERO_GAIT_FIXTURE_H
#define HERO_GAIT_FIXTURE_H
#include "check.h"

#include "clock.h"
#include "hero_gait.h"

#define LEG_M 0.8745f /* hip height, 0.530 of 1.65 m */
#define SETTLE_STEPS (4 * SIM_HZ)
#define RUN_START_X_M 5.0f

typedef struct {
    Terrain ground;
    HeroGait gait;
    HeroMotion motion;
} Walker;

typedef struct { /* a stretch of walking or running straight on at one speed */
    float steps_per_s, step_m;
    float com_top_m, com_bottom_m;
    int32_t com_tops;     /* how often her centre of mass was highest */
    float airborne;       /* part of the time with both feet off the ground */
    float knee_swing_rad; /* the most a knee bent in the air */
    float seconds;
} Stretch;

static inline bool walker_setup(Walker *fixture);
static inline void walker_teardown(Walker *fixture);
static inline void move_on(Walker *w, Vec2 vel_mps);
static inline void move_for(Walker *w, Vec2 vel_mps, int32_t steps);
static inline Stretch watch(Walker *w, float speed_mps, float seconds);
static inline float com_height(const Walker *w);
static inline float knee_bend(const Walker *w, int32_t side);
static inline Vec3 joint(const Walker *w, Joint pair, int32_t side);
static inline float length_between(const Walker *w, Joint a, int32_t side_a, Joint b,
                                   int32_t side_b);
static inline void check_bone_lengths(const Walker *w);

static inline bool walker_setup(Walker *fixture) {
    if (!terrain_init(&fixture->ground, 256, 64)) {
        return false;
    }
    fixture->motion = (HeroMotion){ .pos = { RUN_START_X_M, 31.3f, 0 }, .grounded = true };
    hero_gait_stand(&fixture->gait, &fixture->motion,
                    &(EntitySurroundings){ &fixture->ground, NULL });
    return true;
}

static inline void walker_teardown(Walker *fixture) {
    terrain_shutdown(&fixture->ground);
}

static inline void move_on(Walker *w, Vec2 vel_mps) {
    HeroMotion *m = &w->motion;
    m->vel.x = vel_mps.x;
    m->vel.y = vel_mps.y;
    m->facing_rad = vec2_len(vel_mps) > 0 ? atan2f(vel_mps.y, vel_mps.x) : m->facing_rad;
    const float turn_rad = remainderf(m->facing_rad - m->heading_rad, TAU_F);
    m->turn_radps = clampf(turn_rad / 0.1f, -7, 7);
    m->heading_rad += m->turn_radps * SIM_DT_S;
    m->pos.x += vel_mps.x * SIM_DT_S;
    m->pos.y += vel_mps.y * SIM_DT_S;
    if (m->grounded) {
        m->pos.z = terrain_height(&w->ground, m->pos.x, m->pos.y);
    }
    hero_gait_step(&w->gait, m, &(EntitySurroundings){ &w->ground, NULL }, SIM_DT_S);
}

static inline void move_for(Walker *w, Vec2 vel_mps, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        move_on(w, vel_mps);
    }
}

/* straight on at one speed; the first seconds, in which she gets into it, do not count */
static inline Stretch watch(Walker *w, float speed_mps, float seconds) {
    const Vec2 vel = { speed_mps, 0 };
    Stretch seen = { .com_bottom_m = 9, .seconds = seconds };
    move_for(w, vel, SETTLE_STEPS);
    const int32_t steps = (int32_t)(seconds * SIM_HZ);
    float first_x_m = 0, last_x_m = 0, before_m = 9, now_m = 9;
    int32_t strikes = 0, in_air = 0;
    for (int32_t i = 0; i < steps; i++) {
        const bool was_planted[SIDE_COUNT] = { w->gait.foot[SIDE_LEFT].planted,
                                               w->gait.foot[SIDE_RIGHT].planted };
        move_on(w, vel);
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            if (w->gait.foot[side].planted && !was_planted[side]) {
                last_x_m = w->gait.foot[side].sole.x;
                first_x_m = strikes++ == 0 ? last_x_m : first_x_m;
            }
            if (!w->gait.foot[side].planted) {
                seen.knee_swing_rad = fmaxf(seen.knee_swing_rad, knee_bend(w, side));
            }
        }
        in_air += !w->gait.foot[SIDE_LEFT].planted && !w->gait.foot[SIDE_RIGHT].planted;
        const float next_m = com_height(w);
        seen.com_tops += now_m > before_m && now_m >= next_m && i > 1;
        before_m = now_m;
        now_m = next_m;
        seen.com_top_m = fmaxf(seen.com_top_m, next_m);
        seen.com_bottom_m = fminf(seen.com_bottom_m, next_m);
    }
    seen.step_m = (last_x_m - first_x_m) / (float)(strikes - 1);
    seen.steps_per_s = speed_mps / seen.step_m;
    CHECK_NEAR((float)strikes / seconds, seen.steps_per_s, 1.5f / seconds + 0.01f);
    seen.airborne = (float)in_air / (float)steps;
    return seen;
}

static inline float com_height(const Walker *w) {
    return skeleton_com(&w->gait.body).z;
}

/* 0 with a straight leg */
static inline float knee_bend(const Walker *w, int32_t side) {
    const Vec3 knee = joint(w, JOINT_KNEE, side);
    const Vec3 thigh = vec3_norm(vec3_sub(knee, joint(w, JOINT_HIP, side)));
    const Vec3 shank = vec3_norm(vec3_sub(joint(w, JOINT_ANKLE, side), knee));
    return acosf(clampf(vec3_dot(thigh, shank), -1, 1));
}

static inline Vec3 joint(const Walker *w, Joint pair, int32_t side) {
    return w->gait.body.joint[joint_of(pair, side)];
}

static inline float length_between(const Walker *w, Joint a, int32_t side_a, Joint b,
                                   int32_t side_b) {
    return vec3_len(vec3_sub(joint(w, a, side_a), joint(w, b, side_b)));
}

/* the lengths of the table for 1.65 m, in metres */
static inline void check_bone_lengths(const Walker *w) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        CHECK_NEAR(length_between(w, JOINT_HIP, side, JOINT_KNEE, side), 0.40425, 0.001);
        CHECK_NEAR(length_between(w, JOINT_KNEE, side, JOINT_ANKLE, side), 0.40590, 0.001);
        CHECK_NEAR(length_between(w, JOINT_ANKLE, side, JOINT_BALL, side), 0.14053, 0.001);
        CHECK_NEAR(length_between(w, JOINT_SHOULDER, side, JOINT_ELBOW, side), 0.30690, 0.001);
        CHECK_NEAR(length_between(w, JOINT_ELBOW, side, JOINT_WRIST, side), 0.24090, 0.001);
        CHECK_NEAR(length_between(w, JOINT_WRIST, side, JOINT_HAND, side), 0.17820, 0.001);
    }
    CHECK_NEAR(length_between(w, JOINT_HIP, SIDE_LEFT, JOINT_HIP, SIDE_RIGHT), 0.176, 0.001);
    CHECK_NEAR(length_between(w, JOINT_SHOULDER, SIDE_LEFT, JOINT_SHOULDER, SIDE_RIGHT), 0.284,
               0.001);
    CHECK_NEAR(length_between(w, JOINT_PELVIS, SIDE_LEFT, JOINT_WAIST, SIDE_LEFT), 0.255, 0.001);
    CHECK_NEAR(length_between(w, JOINT_WAIST, SIDE_LEFT, JOINT_NECK, SIDE_LEFT), 0.275, 0.001);
    CHECK_NEAR(length_between(w, JOINT_NECK, SIDE_LEFT, JOINT_HEAD, SIDE_LEFT), 0.135, 0.001);
}
#endif
