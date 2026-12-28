/* triangle: where a straight way goes through a triangle. */
#ifndef TRIANGLE_H
#define TRIANGLE_H
#include <stdbool.h>

#include "vec.h"

/* The way `by` from `from`. out: how far along ab and ac. Moeller and Trumbore 1997. */
static inline bool triangle_crossed(Vec3 from, Vec3 by, const Vec3 corner[3], Vec2 *out) {
    const Vec3 ab = vec3_sub(corner[1], corner[0]), ac = vec3_sub(corner[2], corner[0]);
    const Vec3 p = vec3_cross(by, ac);
    const float det = vec3_dot(ab, p);
    if (fabsf(det) < 1e-9f) {
        return false;
    }
    const Vec3 off = vec3_sub(from, corner[0]), q = vec3_cross(off, ab);
    const float share = vec3_dot(ac, q) / det;
    *out = (Vec2){ vec3_dot(off, p) / det, vec3_dot(by, q) / det };
    return out->x >= 0 && out->y >= 0 && out->x + out->y <= 1 && share >= 0 && share <= 1;
}
#endif
