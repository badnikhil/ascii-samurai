/* clip_parts: how a Clip is made, step by step. Only for clip*.c. */
#ifndef CLIP_PARTS_H
#define CLIP_PARTS_H
#include "clip.h"

typedef struct { /* which joints of the file are ours, and how they lie */
    const Bvh *bvh;
    int32_t joint[CLIP_POINTS], head;
    float waist_share; /* above 0: there is no joint for the waist, it is so far up to the neck */
    int32_t up;        /* the axis of the file that goes up: 0 x, 1 y, 2 z */
    float per_leg;     /* 1 / the length of his leg in units of the file */
    float arm;
    Vec3 head_left, head_up;              /* in the axes of the head joint */
    int32_t blade_tip[2], blade_guard[2]; /* his and that of the other one; -1: not recorded */
} ClipSource;

/* clip_source.c. NULL: all are there */
const char *clip_find_source(ClipSource *source, const Bvh *bvh);
void clip_read_frame(const ClipSource *source, int32_t frame, ClipFrame *out);
/* clip_ground.c: the ground under him is 0, and a foot that stands does not move. false: no memory
 */
bool clip_set_on_ground(Clip *clip);
/* clip_sword.c: from the fists and the forearms. false: no memory */
bool clip_find_sword(Clip *clip);

/* all of a frame but its points */
void clip_blend_ways(ClipFrame *from, const ClipFrame *to, float share);

/* the part of `way` across `axis`, unit; any if there is none */
static inline Vec3 clip_square_to(Vec3 way, Vec3 axis) {
    Vec3 across = vec3_sub(way, vec3_scale(axis, vec3_dot(way, axis)));
    if (vec3_dot(across, across) < 1e-8f) {
        across = vec3_cross(axis, fabsf(axis.x) < 0.7f ? (Vec3){ 1, 0, 0 } : (Vec3){ 0, 1, 0 });
    }
    return vec3_norm(across);
}
#endif
