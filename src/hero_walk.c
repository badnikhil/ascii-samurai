#include "hero_walk.h"

#include <stddef.h>
#include <stdlib.h>

#include "clip.h"
#include "hero_sword_axes.h"

/* Recorded (credits in assets/moves/SOURCE.txt). Not in the repository. */
#define WALK_CLIP "assets/moves/recorded/her_walk_normal_loop_osuF1_B03_94-131.bvh"
#define REST_CLIP "assets/moves/recorded/her_stand_shift_weight_osuF1_A02_3-361.bvh"
/* TASTE: she who was recorded walks in sports clothes. In a hakama, with a sword: quieter. */
#define ARMS_SWING 0.6f
#define LEFT_SWINGS 0.3f /* that arm hangs by the sheath */
#define HIPS_SWING 0.85f
#define HIPS_RISE 0.55f
#define REST_FROM_S 1.5f /* her first shift is not long after */
#define REST_SWING 0.6f  /* she who was recorded shows it, as told to */

#define FLOATS ((int32_t)(sizeof(WalkMoment) / sizeof(float)))

static WalkMoment moment_of(const ClipFrame *frame, Vec3 along_from, float way_rad);
static bool learn_rest(HeroWalk *walk);
static WalkMoment between(const WalkMoment *a, const WalkMoment *b, float share);
static void quieten(WalkMoment *row, int32_t count, bool rests);

HeroWalk *hero_walk_learn(void) {
    Clip clip;
    if (!clip_load(&clip, WALK_CLIP)) {
        return NULL;
    }
    HeroWalk *walk = malloc(sizeof *walk);
    if (walk) {
        ClipFrame first, last;
        clip_sample(&clip, 0, &first);
        clip_sample(&clip, clip_long_s(&clip), &last);
        const Vec3 way = vec3_sub(last.at[CLIP_WAIST], first.at[CLIP_WAIST]);
        for (int32_t i = 0; i < WALK_MOMENTS; i++) {
            ClipFrame frame;
            clip_sample(&clip, clip_long_s(&clip) * (float)i / WALK_MOMENTS, &frame);
            walk->at[i] = moment_of(&frame, first.at[CLIP_WAIST], atan2f(way.y, way.x));
        }
        quieten(walk->at, WALK_MOMENTS, false);
        if (!learn_rest(walk)) {
            free(walk);
            walk = NULL;
        }
    }
    clip_free(&clip);
    return walk;
}

/* she faces the way her hips do on average, and all of it is about its middle */
static bool learn_rest(HeroWalk *walk) {
    Clip clip;
    if (!clip_load(&clip, REST_CLIP)) {
        return false;
    }
    Vec3 left = { 0, 0, 0 }, middle = { 0, 0, 0 };
    for (int32_t round = 0; round < 2; round++) {
        for (int32_t i = 0; i < REST_MOMENTS; i++) {
            ClipFrame frame;
            clip_sample(&clip, clip_long_s(&clip) * (float)i / (REST_MOMENTS - 1), &frame);
            const Vec3 *at = frame.at;
            if (round == 0) {
                left = vec3_add(left, vec3_sub(at[CLIP_HIP], at[CLIP_HIP + 1]));
                middle = vec3_add(middle, vec3_scale(at[CLIP_WAIST], 1.0f / REST_MOMENTS));
            } else {
                walk->rest[i] = moment_of(&frame, middle, atan2f(-left.x, left.y));
            }
        }
    }
    quieten(walk->rest, REST_MOMENTS, true);
    clip_free(&clip);
    return true;
}

WalkMoment hero_walk_at(const HeroWalk *walk, float phase) {
    const float at = (phase - floorf(phase)) * WALK_MOMENTS;
    const int32_t i = (int32_t)at % WALK_MOMENTS;
    return between(&walk->at[i], &walk->at[(i + 1) % WALK_MOMENTS], at - floorf(at));
}

WalkMoment hero_rest_at(const HeroWalk *walk, float stands_s) {
    const float there = 1 - fabsf(1 - fmodf((stands_s + REST_FROM_S) / REST_LONG_S, 2));
    const float at = there * (REST_MOMENTS - 1);
    const int32_t i = (int32_t)fminf(at, REST_MOMENTS - 2);
    return between(&walk->rest[i], &walk->rest[i + 1], at - (float)i);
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
static void quieten(WalkMoment *row, int32_t count, bool rests) {
    for (int32_t k = 0; k < FLOATS; k++) {
        const int32_t arm_k = k - (int32_t)(offsetof(WalkMoment, upper) / sizeof(float));
        const bool is_arm = arm_k >= 0;
        const bool is_left = arm_k / 3 % SIDE_COUNT == SIDE_LEFT;
        const bool is_rise = k == (int32_t)(offsetof(WalkMoment, rise_m) / sizeof(float));
        const float hips = rests ? REST_SWING : is_rise ? HIPS_RISE : HIPS_SWING;
        const float share = !is_arm ? hips : is_left ? LEFT_SWINGS : ARMS_SWING;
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
