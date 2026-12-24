#include "fall_flow.h"

#include <string.h>

#include "hash.h"
#include "physics_constants.h"

#define SALT_LANE 0x77617465u
#define STEP_S (FALL_MOMENT_S / 8)
#define STEPS_A_MOMENT 8
/* Where a sheet of so much water a metre (q) comes apart: 6 q^0.32 metres down (Horeni 1956, as the
 * books on overfalls quote it). */
#define WHOLE_M 6.0f
#define WHOLE_POWER 0.32f
#define BRINK_DEPTH 0.715f /* at the very edge the water is thinner by this and faster (Rouse 1936) */
/* what a ledge leaves of the speed: none of it upwards but a little spring, a part turned outwards */
#define SPRINGS 0.10f
#define THROWN_OUT 0.17f
#define THROWN_MOST_MPS 2.0f
#define LEAVES_ASIDE 0.9f /* m/s for each metre off the middle of the ledge */

typedef struct {
    Vec3 at, vel; /* local: down the stream, to the left, up; from the lip */
    float broken;
    bool is_over; /* the edge */
    bool is_down;
} Parcel;

static float share_of_lane(int32_t lane);
static void follow_lane(FallFlow *flow, const Waterfall *fall, const FallRock *rock, int32_t lane);
static void fall_a_step(Parcel *parcel, FallFlow *flow, const Waterfall *fall,
                        const FallRock *rock, float share);
static const FallColumn *struck(const FallRock *rock, const Waterfall *fall, Vec3 before,
                                Vec3 now);

void fall_flow_make(FallFlow *flow, const Waterfall *fall, const FallRock *rock) {
    memset(flow, 0, sizeof *flow);
    if (!fall->is_there) {
        return;
    }
    float sum = 0;
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        flow->share[lane] = share_of_lane(lane);
        sum += flow->share[lane];
    }
    /* at a free edge water runs at the speed of its own waves: v = sqrt(g d), q = v d */
    const float q = fall->flow_m3s / (2 * FALL_LIP_HALF_M);
    flow->lip_deep_m = cbrtf(q * q / GRAVITY_MPS2);
    flow->lip_mps = sqrtf(GRAVITY_MPS2 * flow->lip_deep_m) / BRINK_DEPTH;
    flow->whole_m = WHOLE_M * powf(q, WHOLE_POWER);
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        flow->share[lane] /= sum;
        follow_lane(flow, fall, rock, lane);
        const int32_t last = (int32_t)(flow->lands_s[lane] / FALL_MOMENT_S);
        flow->foot = vec3_add(flow->foot,
                              vec3_scale(flow->way[lane][last].at, flow->share[lane]));
    }
}

/* the edge is not level: more runs where it is lower, and nearly none at both ends */
static float share_of_lane(int32_t lane) {
    const float u = ((float)lane + 0.5f) / FALL_LANES * 2 - 1;
    const float end = 1 - u * u * u * u * u * u;
    const float lows = 0.70f + 0.24f * sinf(5.3f * u + 0.6f) + 0.20f * sinf(11.7f * u + 2.1f);
    return fmaxf(end * lows, 0.04f);
}

static void follow_lane(FallFlow *flow, const Waterfall *fall, const FallRock *rock,
                        int32_t lane) {
    const float u = ((float)lane + 0.5f) / FALL_LANES * 2 - 1;
    const float ragged = 0.22f * (hash_unit(lane / 5, 0, SALT_LANE) - 0.5f); /* the edge itself */
    Parcel parcel = { .at = { -FALL_BEFORE_LIP_M, u * FALL_LIP_HALF_M, flow->lip_deep_m },
                      .vel = { flow->lip_mps * lerpf(0.85f, 1.15f, flow->share[lane] * FALL_LANES / 2),
                               0, 0 } };
    parcel.at.x += ragged;
    flow->lands_s[lane] = (FALL_MOMENTS - 1) * FALL_MOMENT_S;
    for (int32_t i = 0; i < FALL_MOMENTS; i++) {
        const Vec2 east = { fall->way.x, -fall->way.y }, north = { fall->way.y, fall->way.x };
        const Vec2 level = { parcel.at.x, parcel.at.y };
        flow->way[lane][i].at =
            (Vec3){ vec2_dot(level, east), vec2_dot(level, north), parcel.at.z };
        flow->way[lane][i].broken = parcel.broken;
        if (parcel.is_down) {
            continue;
        }
        for (int32_t step = 0; step < STEPS_A_MOMENT && !parcel.is_down; step++) {
            fall_a_step(&parcel, flow, fall, rock, flow->share[lane]);
        }
        if (parcel.is_down) {
            flow->lands_s[lane] = (float)(i + 1) * FALL_MOMENT_S;
        }
    }
}

static void fall_a_step(Parcel *parcel, FallFlow *flow, const Waterfall *fall,
                        const FallRock *rock, float share) {
    const Vec3 before = parcel->at;
    parcel->is_over = parcel->is_over || parcel->at.x > 0.12f;
    if (parcel->is_over) {
        parcel->vel.z -= GRAVITY_MPS2 * STEP_S;
    }
    parcel->at = vec3_add(parcel->at, vec3_scale(parcel->vel, STEP_S));
    const FallColumn *ledge = struck(rock, fall, before, parcel->at);
    if (parcel->is_over && ledge) {
        const Vec2 middle = waterfall_local(fall, ledge->at);
        const float mps = -parcel->vel.z;
        parcel->at.z = ledge->top_m - fall->lip.z + 0.02f;
        parcel->vel.z = SPRINGS * mps;
        parcel->vel.x = fmaxf(parcel->vel.x, fminf(THROWN_OUT * mps, THROWN_MOST_MPS));
        parcel->vel.y += LEAVES_ASIDE * (parcel->at.y - middle.y);
        parcel->broken = 1;
        if (mps > 2 && flow->strike_count < FALL_STRIKES_MAX) {
            const Vec2 at = vec2_sub(waterfall_world(fall, (Vec2){ parcel->at.x, parcel->at.y }),
                                     (Vec2){ fall->lip.x, fall->lip.y });
            flow->strikes[flow->strike_count++] =
                (FallStrike){ { at.x, at.y, parcel->at.z }, mps, share };
        }
    }
    const float down_m = -parcel->at.z;
    parcel->broken = fmaxf(parcel->broken, clampf(down_m / flow->whole_m, 0, 1));
    if (parcel->at.z <= -fall->high_m) {
        parcel->at.z = -fall->high_m;
        parcel->is_down = true;
    }
}

/* the column whose upper end the water has just come down through */
static const FallColumn *struck(const FallRock *rock, const Waterfall *fall, Vec3 before,
                                Vec3 now) {
    if (now.z >= before.z) {
        return NULL;
    }
    const FallColumn *column = fall_rock_at(rock, waterfall_world(fall, (Vec2){ now.x, now.y }));
    if (!column) {
        return NULL;
    }
    const float top_m = column->top_m - fall->lip.z;
    return now.z <= top_m && top_m < before.z + 0.6f && top_m < -0.4f ? column : NULL;
}
