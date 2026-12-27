/* hero_sword_axes: frames for the sword: along the blade, and against her chest and back. */
#ifndef HERO_SWORD_AXES_H
#define HERO_SWORD_AXES_H
#include "rotation.h"
#include "skeleton.h"

/* exactly along the blade, the edge as near to `edge` as that allows */
static inline BodyAxes axes_along(Vec3 blade, Vec3 edge) {
    const Vec3 left = vec3_cross(edge, blade);
    return body_axes_from(left, vec3_cross(blade, left));
}

static inline BodyAxes axes_turned(const BodyAxes *axes, Vec3 rotation) {
    return body_axes_from(rotation_apply(rotation, axes->left), rotation_apply(rotation, axes->up));
}

static inline Vec3 against(const BodyAxes *axes, Vec3 v) {
    return (Vec3){ vec3_dot(axes->fwd, v), vec3_dot(axes->left, v), vec3_dot(axes->up, v) };
}

static inline BodyAxes axes_against(const BodyAxes *frame, const BodyAxes *axes) {
    return (BodyAxes){ against(frame, axes->fwd), against(frame, axes->left),
                       against(frame, axes->up) };
}

static inline BodyAxes axes_from_within(const BodyAxes *frame, const BodyAxes *axes) {
    return body_axes_from(body_axes_vector(frame, axes->left), body_axes_vector(frame, axes->up));
}
#endif
