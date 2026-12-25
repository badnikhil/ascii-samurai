#include "fall_flow.h"

#include <string.h>

#include "physics_constants.h"

#define LANE_WIDE_M (2 * FALL_LIP_HALF_M / FALL_LANES)
#define EDGE_FROM_M 1.0f /* the edge lies so far from the lip at most, before or behind */
#define EDGE_STEP_M 0.02f
#define LEDGE_UNDER_M 0.35f /* a column so much lower is a ledge, not the edge */
#define SLOWEST_MPS 0.9f    /* for lanes that carry next to nothing */
#define STEP_S (FALL_MOMENT_S / 8)
#define STEPS_A_MOMENT 8
/* Where a sheet of so much water a metre (q) comes apart: 6 q^0.32 metres down (Horeni 1956; 5.89
 * q^0.319 in HR Wallingford report SR 242). */
#define WHOLE_M 6.0f
#define WHOLE_POWER 0.32f
#define BRINK_DEPTH \
    0.715f /* at the very edge the water is thinner by this and faster (Rouse 1936) */
/* what a ledge leaves of the speed: none of it upwards but a little spring, a part turned outwards
 */
#define SPRINGS 0.10f
#define THROWN_OUT 0.17f
#define THROWN_MOST_MPS 2.0f
#define LEAVES_ASIDE 0.9f /* m/s for each metre off the middle of the ledge */

typedef struct {
    Vec3 at, vel; /* local: down the stream, to the left, up; from the lip */
    float broken, edge_m;
    bool is_over; /* the edge */
    bool is_down;
} Parcel;

typedef struct { /* the edge under a lane, metres from the lip */
    float y_m, edge_m, crest_m;
} LipLane;

typedef struct {
    const Waterfall *fall;
    const FallRock *rock;
} FallPlace;

static LipLane lip_of_lane(const Waterfall *fall, const FallRock *rock, int32_t lane);
static float lane_flow(const LipLane *lip, float level_m);
static float level_over(const LipLane lip[FALL_LANES], float flow_m3s);
static float lane_y_m(int32_t lane);
static void follow_lane(FallFlow *flow, const FallPlace *place, const LipLane *lip, int32_t lane);
static void fall_a_step(Parcel *parcel, FallFlow *flow, const FallPlace *place, float share);
static const FallColumn *struck(const FallRock *rock, const Waterfall *fall, Vec3 before, Vec3 now);

void fall_flow_make(FallFlow *flow, const Waterfall *fall, const FallRock *rock) {
    memset(flow, 0, sizeof *flow);
    if (!fall->is_there) {
        return;
    }
    LipLane lip[FALL_LANES];
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        lip[lane] = lip_of_lane(fall, rock, lane);
    }
    flow->level_m = level_over(lip, fall->flow_m3s);
    /* at a free edge water runs at the speed of its own waves: v = sqrt(g d), q = v d */
    const float q = fall->flow_m3s / (2 * FALL_LIP_HALF_M);
    flow->lip_deep_m = cbrtf(q * q / GRAVITY_MPS2);
    flow->lip_mps = sqrtf(GRAVITY_MPS2 * flow->lip_deep_m) / BRINK_DEPTH;
    flow->whole_m = WHOLE_M * powf(q, WHOLE_POWER);
    for (int32_t lane = 0; lane < FALL_LANES; lane++) {
        flow->share[lane] = lane_flow(&lip[lane], flow->level_m) / fall->flow_m3s; /* together 1 */
        follow_lane(flow, &(FallPlace){ fall, rock }, &lip[lane], lane);
        const int32_t last = (int32_t)(flow->lands_s[lane] / FALL_MOMENT_S);
        flow->foot = vec3_add(flow->foot, vec3_scale(flow->way[lane][last].at, flow->share[lane]));
    }
}

/* where the last column under a lane ends, and how high it is */
static LipLane lip_of_lane(const Waterfall *fall, const FallRock *rock, int32_t lane) {
    LipLane lip = { .y_m = lane_y_m(lane), .edge_m = -EDGE_FROM_M, .crest_m = -1 };
    for (float x = -EDGE_FROM_M; x < EDGE_FROM_M; x += EDGE_STEP_M) {
        const FallColumn *column = fall_rock_at(rock, waterfall_world(fall, (Vec2){ x, lip.y_m }));
        if (!column || column->top_m < fall->lip.z - LEDGE_UNDER_M) {
            break;
        }
        lip.edge_m = x;
        lip.crest_m = fmaxf(lip.crest_m, column->top_m - fall->lip.z);
    }
    return lip;
}

/* what goes over a broad crest, m3/s: q = sqrt(g) (2 h / 3)^1.5; at the banks it is slowed */
static float lane_flow(const LipLane *lip, float level_m) {
    const float u = lip->y_m / FALL_LIP_HALF_M, over_m = fmaxf(level_m - lip->crest_m, 0);
    const float bank = 1 - u * u * u * u * u * u;
    return bank * sqrtf(GRAVITY_MPS2) * powf(2 * over_m / 3, 1.5f) * LANE_WIDE_M;
}

/* the stream rises behind the edge until all that comes can go over it */
static float level_over(const LipLane lip[FALL_LANES], float flow_m3s) {
    float low_m = 0, high_m = 2;
    for (int32_t i = 0; i < 24; i++) {
        const float level_m = (low_m + high_m) / 2;
        float sum = 0;
        for (int32_t lane = 0; lane < FALL_LANES; lane++) {
            sum += lane_flow(&lip[lane], level_m);
        }
        *(sum < flow_m3s ? &low_m : &high_m) = level_m;
    }
    return (low_m + high_m) / 2;
}

static float lane_y_m(int32_t lane) {
    return (((float)lane + 0.5f) / FALL_LANES * 2 - 1) * FALL_LIP_HALF_M;
}

static void follow_lane(FallFlow *flow, const FallPlace *place, const LipLane *lip, int32_t lane) {
    const Waterfall *fall = place->fall;
    const float deep_m = 2 * fmaxf(flow->level_m - lip->crest_m, 0) / 3;
    const float mps = fmaxf(sqrtf(GRAVITY_MPS2 * deep_m) / BRINK_DEPTH, SLOWEST_MPS);
    /* it bends down to the edge; before a stone that stands out it stays as high as it is */
    const float falls_m = deep_m > 0 ? flow->level_m - lip->crest_m - BRINK_DEPTH * deep_m : 0;
    Parcel parcel = { .at = { lip->edge_m - FALL_BEFORE_LIP_M, lip->y_m, flow->level_m },
                      .vel = { mps, 0, -falls_m * mps / FALL_BEFORE_LIP_M },
                      .edge_m = lip->edge_m };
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
            fall_a_step(&parcel, flow, place, flow->share[lane]);
        }
        if (parcel.is_down) {
            flow->lands_s[lane] = fminf((float)(i + 1), FALL_MOMENTS - 1) * FALL_MOMENT_S;
        }
    }
}

static void fall_a_step(Parcel *parcel, FallFlow *flow, const FallPlace *place, float share) {
    const Waterfall *fall = place->fall;
    const Vec3 before = parcel->at;
    parcel->is_over = parcel->is_over || parcel->at.x > parcel->edge_m;
    if (parcel->is_over) {
        parcel->vel.z -= GRAVITY_MPS2 * STEP_S;
    }
    parcel->at = vec3_add(parcel->at, vec3_scale(parcel->vel, STEP_S));
    const FallColumn *ledge = struck(place->rock, fall, before, parcel->at);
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
