#include "hero_walk.h"

#include <stddef.h>
#include <stdlib.h>

#include "hero_sword_axes.h"

/* Recorded (credits in assets/moves/SOURCE.txt). Not in the repository. */
#define WALK_CLIP "assets/moves/recorded/her_walk_normal_loop_osuF1_B03_94-131.bvh"
#define RUN_CLIP "assets/moves/recorded/her_run_loop_osuF1_C05_123-147.bvh"
#define SWEEP_CLIP "assets/moves/recorded/sweep_aside_cmu1320_836-914.bvh"
#define THROW_CLIP "assets/moves/recorded/throw_from_the_side_cmu11133_636-948.bvh"
#define THROWS_LEFT_RAD 0.279f /* there: she throws so far to the left of the hips' mean way */
#define KNEEL_CLIP "assets/moves/recorded/kneel_and_rise_cmu2303_12-690.bvh"
#define RUN_STRIKES 0.12f /* the left foot comes down so far into that clip */
#define REST_CLIP "assets/moves/recorded/her_stand_shift_weight_osuF1_A02_3-361.bvh"
#define REST_FROM_S 1.5f /* her first shift is not long after */

#define FLOATS ((int32_t)(sizeof(WalkMoment) / sizeof(float)))

/* TASTE, both. Who was recorded walks in sports clothes. In a hakama, with a sword: quieter, softer
 * and in shorter steps, and the left arm hangs by the sheath. The people of the village have short
 * robes and nothing at their side. */
const WalkManner HER_MANNER = { .left_arm = 0.3f,
                                .right_arm = 0.8f,
                                .hips = 0.85f,
                                .rise = 0.55f,
                                .rest = 0.2f, /* who was recorded shows it, as told to */
                                .steps = 0.86f, /* 0.55 m at a walk */
                                .lower_m = 0.025f,
                                .soles = 0.6f,
                                .turn_sinks = 0.11f,
                                .shoulders_s = 0.09f,
                                .neck_rad = 1.2f,
                                .run_elbows = 1 };
const WalkManner FOLK_MANNER = { .left_arm = 1,
                                 .right_arm = 1,
                                 .hips = 1,
                                 .rise = 0.8f,
                                 .rest = 0.6f,
                                 .rest_arms = 0.6f,
                                 .steps = 0.95f,
                                 .lower_m = 0.012f,
                                 .soles = 1,
                                 .turn_sinks = 0.01f, /* they turn their heads all the time */
                                 .shoulders_s = 0.35f,
                                 .neck_rad = 1.9f, /* over the shoulder */
                                 .run_elbows = 0.45f, /* who was recorded flaps hers */
                                 .run_trunk = 1,
                                 .kicks = 0.42f }; /* as in RUN_CLIP */

static WalkMoment moment_of(const ClipFrame *frame, Vec3 along_from, float way_rad);
static bool learn(WalkMoment *row, int32_t count, const char *path, float from);
static WalkMoment stride_at(const WalkMoment *row, float phase);
static WalkMoment along_row(const WalkMoment *row, int32_t count, float share);
static WalkMoment between(const WalkMoment *a, const WalkMoment *b, float share);
static void quieten(WalkMoment *row, int32_t count, const WalkManner *manner, bool rests);

HeroWalk *hero_walk_learn(const WalkManner *manner) {
    HeroWalk *walk = calloc(1, sizeof *walk);
    if (!walk || !learn(walk->at, WALK_MOMENTS, WALK_CLIP, 0) ||
        !learn(walk->run, WALK_MOMENTS, RUN_CLIP, RUN_STRIKES) ||
        !learn(walk->rest, REST_MOMENTS, REST_CLIP, 0) ||
        !learn(walk->sweep, SWEEP_MOMENTS, SWEEP_CLIP, 0) ||
        !learn(walk->thrown, THROW_MOMENTS, THROW_CLIP, 0) || !clip_load(&walk->kneel, KNEEL_CLIP)) {
        free(walk);
        return NULL;
    }
    for (int32_t i = 0; i < THROW_MOMENTS; i++) {
        walk->thrown[i].pelvis_yaw -= THROWS_LEFT_RAD;
        walk->thrown[i].chest_yaw -= THROWS_LEFT_RAD;
    }
    walk->manner = *manner;
    for (int32_t i = 0; i < WALK_MOMENTS; i++) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            Vec3 *upper = &walk->run[i].upper[side];
            upper->y *= manner->run_elbows;
            *upper = vec3_norm(*upper);
        }
    }
    quieten(walk->at, WALK_MOMENTS, manner, false);
    quieten(walk->run, WALK_MOMENTS, manner, false);
    quieten(walk->rest, REST_MOMENTS, manner, true);
    return walk;
}

void hero_walk_forget(HeroWalk *walk) {
    if (walk) {
        clip_free(&walk->kneel);
        free(walk);
    }
}

/* She faces the way her hips do on average, and all of it is about its middle. A stride begins
 * `from` its clip, a share of it, and goes round. */
static bool learn(WalkMoment *row, int32_t count, const char *path, float from) {
    Clip clip;
    if (!clip_load(&clip, path)) {
        return false;
    }
    Vec3 left = { 0, 0, 0 }, middle = { 0, 0, 0 };
    for (int32_t round = 0; round < 2; round++) {
        for (int32_t i = 0; i < count; i++) {
            const float at_share = from + (float)i / (float)count;
            ClipFrame frame;
            clip_sample(&clip, clip_long_s(&clip) * (at_share - floorf(at_share)), &frame);
            const Vec3 *at = frame.at;
            if (round == 0) {
                left = vec3_add(left, vec3_sub(at[CLIP_HIP], at[CLIP_HIP + 1]));
                middle = vec3_add(middle, vec3_scale(at[CLIP_WAIST], 1.0f / (float)count));
            } else {
                row[i] = moment_of(&frame, middle, atan2f(-left.x, left.y));
            }
        }
    }
    clip_free(&clip);
    return true;
}

WalkMoment hero_walk_at(const HeroWalk *walk, float phase) {
    return stride_at(walk->at, phase);
}

WalkMoment hero_stride_at(const HeroWalk *walk, float phase, float run) {
    const WalkMoment walks = stride_at(walk->at, phase), runs = stride_at(walk->run, phase);
    return between(&walks, &runs, run);
}

static WalkMoment stride_at(const WalkMoment *row, float phase) {
    const float at = (phase - floorf(phase)) * WALK_MOMENTS;
    const int32_t i = (int32_t)at % WALK_MOMENTS;
    return between(&row[i], &row[(i + 1) % WALK_MOMENTS], at - floorf(at));
}

WalkMoment hero_rest_at(const HeroWalk *walk, float stands_s) {
    const float there = 1 - fabsf(1 - fmodf((stands_s + REST_FROM_S) / REST_LONG_S, 2));
    return along_row(walk->rest, REST_MOMENTS, there);
}

WalkMoment hero_sweep_at(const HeroWalk *walk, float share) {
    return along_row(walk->sweep, SWEEP_MOMENTS, clampf(share, 0, 1));
}

WalkMoment hero_throw_at(const HeroWalk *walk, float time_s) {
    return along_row(walk->thrown, THROW_MOMENTS, clampf(time_s / THROW_LONG_S, 0, 1));
}

static WalkMoment along_row(const WalkMoment *row, int32_t count, float share) {
    const float at = share * (float)(count - 1);
    const int32_t i = (int32_t)fminf(at, (float)(count - 2));
    return between(&row[i], &row[i + 1], at - (float)i);
}

static WalkMoment between(const WalkMoment *a, const WalkMoment *b, float share) {
    WalkMoment out;
    for (int32_t k = 0; k < FLOATS; k++) {
        ((float *)&out)[k] = lerpf(((const float *)a)[k], ((const float *)b)[k], share);
    }
    return out;
}

static WalkMoment moment_of(const ClipFrame *frame, Vec3 along_from, float way_rad) {
    const Vec3 *at = frame->at, turn = { 0, 0, -way_rad };
    const Vec3 hips = rotation_apply(turn, vec3_sub(at[CLIP_HIP], at[CLIP_HIP + 1]));
    const Vec3 wide = rotation_apply(turn, vec3_sub(at[CLIP_SHOULDER], at[CLIP_SHOULDER + 1]));
    const Vec3 spine = rotation_apply(turn, vec3_sub(at[CLIP_NECK], at[CLIP_WAIST]));
    const Vec3 middle = vec3_lerp(at[CLIP_HIP], at[CLIP_HIP + 1], 0.5f);
    const Vec3 off = rotation_apply(turn, vec3_sub(middle, along_from));
    WalkMoment out = { .pelvis_yaw = atan2f(-hips.x, hips.y),
                       .pelvis_roll = asinf(hips.z / vec3_len(hips)),
                       .chest_yaw = atan2f(-wide.x, wide.y),
                       .chest_roll = asinf(wide.z / vec3_len(wide)),
                       .sway_m = off.y * HIP_HEIGHT_M,
                       .rise_m = middle.z * HIP_HEIGHT_M };
    const BodyAxes chest = body_axes_from(wide, spine);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 elbow = at[CLIP_ELBOW + side];
        const Vec3 upper = vec3_norm(vec3_sub(elbow, at[CLIP_SHOULDER + side]));
        const Vec3 fore = vec3_norm(vec3_sub(at[CLIP_WRIST + side], elbow));
        out.upper[side] = against(&chest, rotation_apply(turn, upper));
        out.fore[side] = against(&chest, rotation_apply(turn, fore));
    }
    return out;
}

/* Everything swings less about its middle, which for hips and breast is straight ahead and level.
 */
static void quieten(WalkMoment *row, int32_t count, const WalkManner *manner, bool rests) {
    for (int32_t k = 0; k < FLOATS; k++) {
        const int32_t arm_k = k - (int32_t)(offsetof(WalkMoment, upper) / sizeof(float));
        const bool is_arm = arm_k >= 0;
        const bool is_left = arm_k / 3 % SIDE_COUNT == SIDE_LEFT;
        const bool is_rise = k == (int32_t)(offsetof(WalkMoment, rise_m) / sizeof(float));
        const float hips = rests ? manner->rest : is_rise ? manner->rise : manner->hips;
        const float share = !is_arm ? hips : is_left ? manner->left_arm : manner->right_arm;
        float middle = 0;
        for (int32_t i = 0; i < count; i++) {
            middle += ((float *)&row[i])[k] / (float)count;
        }
        for (int32_t i = 0; i < count; i++) {
            float *value = &((float *)&row[i])[k];
            *value = share * (*value - middle) + (is_arm ? middle : 0);
        }
    }
}
