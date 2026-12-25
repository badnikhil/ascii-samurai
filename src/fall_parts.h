/* fall_parts: what fall_begin.c and fall.c share; nobody else includes it. */
#ifndef FALL_PARTS_H
#define FALL_PARTS_H
#include "fall.h"

#define TRUNK_M 0.115f

/* how thick he is at a joint, and the share of him that hangs there */
extern const float FALL_RADIUS_M[JOINT_COUNT], FALL_WEIGHT[JOINT_COUNT];

/* `left_one`: the left of a pair of joints that lie across the body */
static inline BodyAxes axes_between(const Vec3 *at, Joint left_one, Vec3 up) {
    return body_axes_from(vec3_sub(at[left_one], at[left_one + 1]), up);
}

static inline BodyAxes fall_hips_of(const Vec3 *at) {
    return axes_between(at, JOINT_HIP, vec3_sub(at[JOINT_WAIST], at[JOINT_PELVIS]));
}

/* from the trunk, a rod from the pelvis to the neck */
static inline Vec3 fall_off_trunk(const Fall *fall, int32_t joint) {
    const Vec3 low = fall->at[JOINT_PELVIS], rod = vec3_sub(fall->at[JOINT_NECK], low);
    const Vec3 at = vec3_sub(fall->at[joint], low);
    return vec3_sub(at, vec3_scale(rod, clampf(vec3_dot(at, rod) / vec3_dot(rod, rod), 0, 1)));
}

static inline BodyAxes fall_chest_of(const Vec3 *at) {
    return axes_between(at, JOINT_SHOULDER, vec3_sub(at[JOINT_NECK], at[JOINT_WAIST]));
}

/* of a place in the world */
static inline Vec3 fall_from_origin(const Fall *fall, Vec3 at) {
    return (Vec3){ at.x - fall->origin.x, at.y - fall->origin.y, at.z };
}
#endif
