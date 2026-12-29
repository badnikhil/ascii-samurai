/* archery_hand: the little geometry that her hands on the bow share: archery_moves.c says where they
 * go, archery_pose.c puts them there. */
#ifndef ARCHERY_HAND_H
#define ARCHERY_HAND_H
#include "skeleton.h"

/* the nock in her right hand, between thumb and bent forefinger: along the hand from the wrist,
 * towards the thumb, out of the palm */
#define NOCK_AHEAD_M 0.082f
#define NOCK_THUMB_M 0.018f
#define NOCK_OFF_PALM_M 0.040f

/* upright, turned as her breast */
static inline BodyAxes upright(const Skeleton *body) {
    const Vec3 fwd = vec3_norm((Vec3){ body->chest.fwd.x, body->chest.fwd.y, 0 });
    return (BodyAxes){ fwd, { -fwd.y, fwd.x, 0 }, { 0, 0, 1 } };
}

static inline Vec3 square_to(Vec3 v, Vec3 to) {
    return vec3_norm(vec3_sub(v, vec3_scale(to, vec3_dot(v, to))));
}

/* from the wrist to the nock in a right hand */
static inline Vec3 to_nock(Vec3 fingers, Vec3 palm) {
    const Vec3 thumb = vec3_cross(fingers, palm);
    return vec3_add(vec3_scale(fingers, NOCK_AHEAD_M),
                    vec3_add(vec3_scale(thumb, NOCK_THUMB_M), vec3_scale(palm, NOCK_OFF_PALM_M)));
}
#endif
