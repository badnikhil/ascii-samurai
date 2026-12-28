/* The timbers under the straw, as in an old farmhouse: rafters lean against each other in pairs
 * over the ridge, a beam goes up along each hip, and shorter rafters lean on those. */
#include <math.h>

#include "hash.h"
#include "roof_fire.h"

#define APART_M 1.4f
#define INSIDE_WALL_M 0.15f
#define UNDER_STRAW_M 0.08f
#define SHORTEST_M 0.6f
#define HELD_SHARE 0.3f /* of the pairs: these hold out, and stand over the ruin */
#define BREAKS_LEAST 0.34f
#define BREAKS_MOST 0.60f
#define HOLDS_OUT 2.0f

typedef struct {
    RoofFire *roof;
    Vec2 reach_m; /* half of the roof */
    Vec2 foot_m;  /* half of the room between the walls */
    float hip_m;  /* so far in the hips go */
    int32_t pairs;
} Frame;

static int32_t add(Frame *frame, Vec2 low, Vec2 high);
static void add_pairs(Frame *frame);
static void add_ends(Frame *frame);
static void add_ridge(Frame *frame);
static int32_t nearest_pair(const Frame *frame, float x);

void roof_frame_lay(RoofFire *roof) {
    const House *house = &roof->house;
    const Vec2 half = house->walls.half_m;
    Frame frame = { .roof = roof,
                    .reach_m = { half.x + house->eave_out_m, half.y + house->eave_out_m },
                    .foot_m = { half.x - INSIDE_WALL_M, half.y - INSIDE_WALL_M } };
    frame.hip_m = fminf(house->gable_in_m, frame.reach_m.y);
    roof->timber_count = 0;
    add_pairs(&frame); /* first: the others lean on them */
    add_ridge(&frame);
    add_ends(&frame);
}

/* -1: too short, or there is no room for it */
static int32_t add(Frame *frame, Vec2 low, Vec2 high) {
    RoofFire *roof = frame->roof;
    const House *house = &roof->house;
    if (vec2_len(vec2_sub(high, low)) < SHORTEST_M || roof->timber_count == ROOF_TIMBERS_MAX) {
        return -1;
    }
    const float under_m = house->roof_thick_m + UNDER_STRAW_M;
    const float luck = hash_unit(roof->timber_count, 2, house->seed);
    RoofTimber *timber = &roof->timbers[roof->timber_count];
    *timber = (RoofTimber){ .low = { low.x, low.y, roof_place(house, low).z - under_m },
                            .high = { high.x, high.y, roof_place(house, high).z - under_m },
                            .breaks_at = lerpf(BREAKS_LEAST, BREAKS_MOST, luck),
                            .leans_on = -1 };
    return roof->timber_count++;
}

/* From the front and the back wall up. Pair n is timbers 2 n and 2 n + 1. */
static void add_pairs(Frame *frame) {
    RoofFire *roof = frame->roof;
    const float ridge_m = frame->reach_m.x - frame->hip_m;
    const int32_t gaps = (int32_t)fmaxf(ceilf(2 * ridge_m / APART_M), 1);
    frame->pairs = gaps + 1;
    for (int32_t i = 0; i < frame->pairs; i++) {
        const float x = lerpf(-ridge_m, ridge_m, (float)i / (float)gaps);
        const int32_t front = add(frame, (Vec2){ x, -frame->foot_m.y }, (Vec2){ x, 0 });
        const int32_t back = add(frame, (Vec2){ x, frame->foot_m.y }, (Vec2){ x, 0 });
        roof->timbers[front].leans_on = back;
        roof->timbers[back].leans_on = front;
        if (hash_unit(i, 1, roof->house.seed) < HELD_SHARE) {
            roof->timbers[front].breaks_at = roof->timbers[back].breaks_at = HOLDS_OUT;
        }
    }
}

static void add_ridge(Frame *frame) {
    RoofFire *roof = frame->roof;
    for (int32_t i = 0; i + 1 < frame->pairs; i++) {
        const Vec3 from = roof->timbers[2 * i].high, to = roof->timbers[2 * i + 2].high;
        const int32_t beam = add(frame, (Vec2){ from.x, 0 }, (Vec2){ to.x, 0 });
        if (beam >= 0) {
            roof->timbers[beam].leans_on = 2 * i;
        }
    }
}

/* the hips, and the rafters on either side of each up to it */
static void add_ends(Frame *frame) {
    RoofFire *roof = frame->roof;
    const Vec2 foot = frame->foot_m, reach = frame->reach_m;
    const float in_m = frame->hip_m;
    for (int32_t corner = 0; corner < 4 && in_m > 0; corner++) {
        const float sx = corner & 1 ? 1 : -1, sy = corner & 2 ? 1 : -1;
        const Vec2 top = { reach.x - in_m, reach.y - in_m };
        const int32_t hip =
            add(frame, (Vec2){ sx * foot.x, sy * foot.y }, (Vec2){ sx * top.x, sy * top.y });
        if (hip < 0) {
            continue;
        }
        roof->timbers[hip].leans_on = nearest_pair(frame, sx * top.x);
        for (float out_m = APART_M; out_m < in_m; out_m += APART_M) {
            const float x = reach.x - out_m, y = reach.y - out_m; /* there they meet the hip */
            const int32_t jacks[2] = {
                add(frame, (Vec2){ sx * x, sy * foot.y }, (Vec2){ sx * x, sy * y }),
                add(frame, (Vec2){ sx * foot.x, sy * y }, (Vec2){ sx * x, sy * y })
            };
            for (int32_t k = 0; k < 2; k++) {
                if (jacks[k] >= 0) {
                    roof->timbers[jacks[k]].leans_on = hip;
                }
            }
        }
    }
}

static int32_t nearest_pair(const Frame *frame, float x) {
    int32_t nearest = -1;
    float best_m = INFINITY;
    for (int32_t i = 0; i < frame->pairs; i++) {
        const float far_m = fabsf(frame->roof->timbers[2 * i].low.x - x);
        if (far_m < best_m) {
            best_m = far_m;
            nearest = 2 * i;
        }
    }
    return nearest;
}
