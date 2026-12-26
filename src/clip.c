#include "clip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clip_parts.h"
#include "hero_shape.h"

#define FLOATS ((int32_t)(sizeof(ClipFrame) / sizeof(float)))
#define BLADE_LEGS 1.2f /* about where the point is, from the fists */
#define FASTEST_STEP_S 0.01f

bool clip_load(Clip *clip, const char *path) {
    *clip = (Clip){ 0 };
    Bvh bvh;
    if (!bvh_load(&bvh, path)) {
        return false;
    }
    const char *wrong = clip_make(clip, &bvh);
    bvh_free(&bvh);
    if (wrong) {
        fprintf(stderr, "clip: %s: %s\n", path, wrong);
    }
    return !wrong;
}

const char *clip_make(Clip *clip, const Bvh *bvh) {
    *clip = (Clip){ .frames = bvh->frames, .frame_s = bvh->frame_s };
    ClipSource source;
    const char *wrong = clip_find_source(&source, bvh);
    if (wrong) {
        return wrong;
    }
    clip->arm = source.arm;
    clip->frame = calloc((size_t)clip->frames, sizeof *clip->frame);
    if (!clip->frame) {
        return "out of memory";
    }
    for (int32_t i = 0; i < clip->frames; i++) {
        clip_read_frame(&source, i, &clip->frame[i]);
    }
    if (!clip_set_on_ground(clip) || !clip_find_sword(clip)) {
        clip_free(clip);
        return "out of memory";
    }
    return NULL;
}

void clip_free(Clip *clip) {
    free(clip->frame);
    *clip = (Clip){ 0 };
}

float clip_long_s(const Clip *clip) {
    return (float)(clip->frames - 1) * clip->frame_s;
}

void clip_sample(const Clip *clip, float time_s, ClipFrame *out) {
    const float at = clampf(time_s / clip->frame_s, 0, (float)(clip->frames - 1));
    const int32_t first = (int32_t)at, last = clip->frames - 1;
    float weight[4], sum[FLOATS] = { 0 };
    shape_weights(at - (float)first, weight);
    for (int32_t k = 0; k < 4; k++) {
        const int32_t i = first + k - 1;
        float from[FLOATS];
        memcpy(from, &clip->frame[i < 0 ? 0 : i > last ? last : i], sizeof from);
        for (int32_t n = 0; n < FLOATS; n++) {
            sum[n] += weight[k] * from[n];
        }
    }
    memcpy(out, sum, sizeof sum);
    const BodyAxes head = body_axes_from(out->head_left, out->head_up);
    out->head_left = head.left;
    out->head_up = head.up;
    out->blade = vec3_norm(out->blade);
    out->edge = clip_square_to(out->edge, out->blade);
    out->left_holds = clampf(out->left_holds, 0, 1);
}

void clip_blend_ways(ClipFrame *from, const ClipFrame *to, float share) {
    from->head_left = vec3_norm(vec3_lerp(from->head_left, to->head_left, share));
    from->head_up = clip_square_to(vec3_lerp(from->head_up, to->head_up, share), from->head_left);
    from->blade = vec3_norm(vec3_lerp(from->blade, to->blade, share));
    from->edge = clip_square_to(vec3_lerp(from->edge, to->edge, share), from->blade);
    from->left_holds = lerpf(from->left_holds, to->left_holds, share);
}

float clip_fastest_s(const Clip *clip, float from_s, float to_s) {
    float best_s = from_s, best = -1;
    Vec3 was = { 0, 0, 0 };
    for (float t = from_s; t <= to_s; t += FASTEST_STEP_S) {
        ClipFrame frame;
        clip_sample(clip, t, &frame);
        const Vec3 tip =
            vec3_add(frame.at[CLIP_WRIST + SIDE_RIGHT], vec3_scale(frame.blade, BLADE_LEGS));
        const float way = vec3_len(vec3_sub(tip, was));
        if (t > from_s && way > best) {
            best = way;
            best_s = t - 0.5f * FASTEST_STEP_S;
        }
        was = tip;
    }
    return best_s;
}
