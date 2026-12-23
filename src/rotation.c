#include "rotation.h"

#include <math.h>

/* Beyond a third of a turn the antisymmetric part of the matrix goes to zero and loses digits,
 * so the axis is extracted from the symmetric part instead. */
#define NEAR_PI_TWO_COS (-1.0f)

static Vec3 symmetric_axis(const BodyAxes *from, const BodyAxes *to, float cos_theta, Vec3 anti);

Vec3 rotation_apply(Vec3 rotation, Vec3 v) {
    const float angle_sq = vec3_dot(rotation, rotation);
    if (angle_sq == 0.0f) {
        return v;
    }
    const float angle = sqrtf(angle_sq);
    const float half_sin = sinf(0.5f * angle); /* 1 - cos would lose its digits at small angles */
    const float k_cross = sinf(angle) / angle;
    const float k_double = 2.0f * half_sin * half_sin / angle_sq;
    Vec3 cross = vec3_cross(rotation, v);
    Vec3 double_cross = vec3_cross(rotation, cross);
    return vec3_add(v, vec3_add(vec3_scale(cross, k_cross), vec3_scale(double_cross, k_double)));
}

Vec3 rotation_between(const BodyAxes *from, const BodyAxes *to) {
    Vec3 anti = vec3_add(vec3_add(vec3_cross(from->fwd, to->fwd), vec3_cross(from->left, to->left)),
                         vec3_cross(from->up, to->up));
    float two_sin = vec3_len(anti);
    float two_cos = vec3_dot(from->fwd, to->fwd) + vec3_dot(from->left, to->left) +
                    vec3_dot(from->up, to->up) - 1.0f;
    float angle = atan2f(two_sin, two_cos);
    if (angle == 0.0f) {
        return (Vec3){ 0 };
    }
    Vec3 axis = two_cos < NEAR_PI_TWO_COS ? symmetric_axis(from, to, 0.5f * two_cos, anti)
                                          : vec3_norm(anti);
    return vec3_scale(axis, angle);
}

static Vec3 symmetric_axis(const BodyAxes *from, const BodyAxes *to, float cos_theta, Vec3 anti) {
    Vec3 rx = body_axes_vector(from, (Vec3){ to->fwd.x, to->left.x, to->up.x });
    Vec3 ry = body_axes_vector(from, (Vec3){ to->fwd.y, to->left.y, to->up.y });
    Vec3 rz = body_axes_vector(from, (Vec3){ to->fwd.z, to->left.z, to->up.z });
    Vec3 raw;
    if (rx.x >= ry.y && rx.x >= rz.z) {
        raw = (Vec3){ rx.x - cos_theta, 0.5f * (rx.y + ry.x), 0.5f * (rx.z + rz.x) };
    } else if (ry.y >= rz.z) {
        raw = (Vec3){ 0.5f * (rx.y + ry.x), ry.y - cos_theta, 0.5f * (ry.z + rz.y) };
    } else {
        raw = (Vec3){ 0.5f * (rx.z + rz.x), 0.5f * (ry.z + rz.y), rz.z - cos_theta };
    }
    Vec3 axis = vec3_norm(raw);
    /* match the sign of sin(theta) * axis when theta is not exactly pi */
    return vec3_dot(axis, anti) < 0.0f ? vec3_scale(axis, -1.0f) : axis;
}
