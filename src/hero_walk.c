#include "hero_walk.h"

#include <stddef.h>
#include <stdlib.h>

#include "clip.h"
#include "hero_sword_axes.h"

/* Recorded (credits in assets/moves/SOURCE.txt). Not in the repository. */
#define WALK_CLIP "assets/moves/recorded/her_walk_normal_loop_osuF1_B03_94-131.bvh"
/* TASTE: she who was recorded walks in sports clothes. In a hakama, with a sword: quieter. */
#define ARMS_SWING 0.6f
#define LEFT_SWINGS 0.3f /* that arm hangs by the sheath */
#define HIPS_SWING 0.85f
#define HIPS_RISE 0.55f

#define FLOATS ((int32_t)(sizeof(WalkMoment) / sizeof(float)))

static WalkMoment moment_of(const ClipFrame *frame, Vec3 along_from, float way_rad);
static void quieten(HeroWalk *walk);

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
        quieten(walk);
    }
    clip_free(&clip);
    return walk;
}

WalkMoment hero_walk_at(const HeroWalk *walk, float phase) {
    const float at = (phase - floorf(phase)) * WALK_MOMENTS;
    const int32_t i = (int32_t)at % WALK_MOMENTS;
    const float *a = (const float *)&walk->at[i];
    const float *b = (const float *)&walk->at[(i + 1) % WALK_MOMENTS];
    WalkMoment out;
    for (int32_t k = 0; k < FLOATS; k++) {
        ((float *)&out)[k] = lerpf(a[k], b[k], at - floorf(at));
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
static void quieten(HeroWalk *walk) {
    for (int32_t k = 0; k < FLOATS; k++) {
        const bool is_arm = k >= (int32_t)(offsetof(WalkMoment, upper) / sizeof(float));
        const bool is_rise = k == (int32_t)(offsetof(WalkMoment, rise_m) / sizeof(float));
        const int32_t arm_k = k - (int32_t)(offsetof(WalkMoment, upper) / sizeof(float));
        const bool is_left = arm_k / 3 % SIDE_COUNT == SIDE_LEFT;
        const float share = is_arm    ? is_left ? LEFT_SWINGS : ARMS_SWING
                            : is_rise ? HIPS_RISE
                                      : HIPS_SWING;
        float middle = 0;
        for (int32_t i = 0; i < WALK_MOMENTS; i++) {
            middle += ((float *)&walk->at[i])[k] / WALK_MOMENTS;
        }
        for (int32_t i = 0; i < WALK_MOMENTS; i++) {
            float *value = &((float *)&walk->at[i])[k];
            *value = share * (*value - middle) + (is_arm ? middle : 0);
        }
    }
}
