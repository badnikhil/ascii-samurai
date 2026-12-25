#include "fall_force.h"

#include "physics_constants.h"

#define WATER_KGM3 1000.0f
#define WADER_WIDE_M 0.36f /* of both legs and the hips, as the water meets them */
#define WADER_DRAG 1.0f    /* of a rounded post at this speed */
#define WADER_PUSH_N \
    130.0f /* what a person can keep up against the water, a quarter of her weight: assumed */
#define BODY_WEIGHT_N (55.0f * GRAVITY_MPS2)
#define RESTS_MPS 0.05f
#define REACH_M 14.0f /* nothing of the fall is farther from the lip */
#define FAR_FROM_IT_M 80.0f

static float lane_wide_m(void);
static Vec3 lane_at(const FallFlow *flow, int32_t lane, float z, Vec3 *out_mps);
static float arrives_kg_s(const FallWater *water, Vec3 at, float radius_m, Vec3 *out_mps);

float fall_depth_m(const FallWater *water, Vec3 at) {
    const Vec2 off = { at.x - water->fall->lip.x, at.y - water->fall->lip.y };
    float level_m;
    if (!water->fall->is_there || vec2_len(off) > FAR_FROM_IT_M ||
        !waterfall_level_at(water->fall, (Vec2){ at.x, at.y }, &level_m)) {
        return 0;
    }
    return fmaxf(level_m - at.z, 0);
}

float fall_weight_n(const FallWater *water, Vec3 feet, float radius_m, float height_m) {
    if (!water->fall->is_there) {
        return 0;
    }
    Vec3 mps;
    const Vec3 head = { feet.x, feet.y, feet.z + height_m };
    const float kg_s = arrives_kg_s(water, head, radius_m, &mps);
    return kg_s * fmaxf(-mps.z, 0);
}

/* the force that drag takes grows with the square of the speed: with WADER_PUSH_N she comes to
 * `most`; and what presses her down takes from what is left to walk with */
float fall_pace_factor(float pace_mps, float depth_m, float weight_n) {
    const float front_m2 = WADER_WIDE_M * depth_m;
    const float drag_n = 0.5f * WATER_KGM3 * WADER_DRAG * front_m2 * pace_mps * pace_mps;
    return 1 / (sqrtf(1 + drag_n / WADER_PUSH_N) * (1 + weight_n / BODY_WEIGHT_N));
}

void fall_carry_bodies(const FallWater *water, Bodies *bodies, float dt_s) {
    if (!water->fall->is_there) {
        return;
    }
    for (int32_t i = 0; i < bodies->awake_count; i++) {
        const BodyId id = bodies->awake[i];
        const Vec3 at = { bodies->pos_x[id], bodies->pos_y[id], bodies->pos_z[id] };
        const Vec2 off = { at.x - water->fall->lip.x, at.y - water->fall->lip.y };
        if (vec2_len(off) > REACH_M || (bodies->flags[id] & BODY_KINEMATIC)) {
            continue;
        }
        const Vec3 vel = { bodies->vel_x[id], bodies->vel_y[id], bodies->vel_z[id] };
        const float r = bodies->radius_m[id], mass = bodies->mass_kg[id];
        Vec3 now = vel, mps;
        /* it takes the speed of the water as fast as the mass that strikes it is against its own */
        const float kg_s = arrives_kg_s(water, at, r, &mps);
        if (kg_s <= 0 && vec3_len(vel) < RESTS_MPS) {
            continue; /* it lies on the bottom, and may sleep */
        }
        now = vec3_lerp(now, mps, 1 - expf(-kg_s / mass * dt_s));
        if (fall_depth_m(water, at) > 0) { /* drag of a ball in water, and what it weighs less */
            const float drag_per_m =
                0.5f * WATER_KGM3 * SPHERE_DRAG_COEFFICIENT * PI_F * r * r / mass;
            const float lift = WATER_KGM3 * 4.0f / 3.0f * PI_F * r * r * r / mass;
            now = vec3_scale(now, 1 / (1 + drag_per_m * vec3_len(now) * dt_s));
            now.z += fminf(lift, 1) * GRAVITY_MPS2 * dt_s;
        }
        const Vec3 change = vec3_sub(now, vel);
        if (vec3_dot(change, change) > 1e-6f) {
            (void)bodies_set_velocity(bodies, id, now);
        }
    }
}

static float lane_wide_m(void) {
    return 2 * FALL_LIP_HALF_M / FALL_LANES;
}

/* the water of the lanes that go through a disc round `at`, and its mean velocity there */
static float arrives_kg_s(const FallWater *water, Vec3 at, float radius_m, Vec3 *out_mps) {
    const FallFlow *flow = water->flow;
    const Vec3 off = vec3_sub(at, water->fall->lip);
    float kg_s = 0;
    Vec3 sum = { 0, 0, 0 };
    *out_mps = sum;
    if (off.z >= 0 || off.z <= -water->fall->high_m) {
        return 0;
    }
    const float reach_m = radius_m + lane_wide_m() / 2;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        Vec3 mps;
        const Vec3 there = lane_at(flow, lane, off.z, &mps);
        const float far_m = hypotf(there.x - off.x, there.y - off.y);
        /* the sheet spreads as it breaks up: some of it goes by on both sides */
        const float covered = clampf((reach_m - far_m) / lane_wide_m(), 0, 1);
        const float part = covered * WATER_KGM3 * water->fall->flow_m3s * water->fall->fullness *
                           flow->share[lane];
        kg_s += part;
        sum = vec3_add(sum, vec3_scale(mps, part));
    }
    if (kg_s > 0) {
        *out_mps = vec3_scale(sum, 1 / kg_s);
    }
    return kg_s;
}

/* where the water of a lane comes through that height for the first time, from the lip */
static Vec3 lane_at(const FallFlow *flow, int32_t lane, float z, Vec3 *out_mps) {
    int32_t moment = 1;
    while (moment < FALL_MOMENTS - 1 && flow->way[lane][moment].at.z > z) {
        moment++;
    }
    const Vec3 before = flow->way[lane][moment - 1].at, after = flow->way[lane][moment].at;
    const float drop = before.z - after.z;
    *out_mps = vec3_scale(vec3_sub(after, before), 1 / FALL_MOMENT_S);
    return vec3_lerp(before, after, drop > 0 ? clampf((before.z - z) / drop, 0, 1) : 0);
}
