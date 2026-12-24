/* mat4: the few 4 x 4 matrices the perspective picture needs, column-major as OpenGL reads them:
 * m[column * 4 + row]. A point is a column vector on the right. */
#ifndef MAT4_H
#define MAT4_H
#include <math.h>
#include <stdint.h>

#include "vec.h"

typedef struct {
    float m[16];
} Mat4;

typedef struct {
    float x, y, z, w;
} Vec4;

static inline Mat4 mat4_mul(const Mat4 *a, const Mat4 *b) {
    Mat4 out;
    for (int32_t col = 0; col < 4; col++) {
        for (int32_t row = 0; row < 4; row++) {
            float sum = 0;
            for (int32_t k = 0; k < 4; k++) {
                sum += a->m[k * 4 + row] * b->m[col * 4 + k];
            }
            out.m[col * 4 + row] = sum;
        }
    }
    return out;
}

static inline Vec4 mat4_point(const Mat4 *a, Vec3 p) {
    const float *m = a->m;
    return (Vec4){ m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                   m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                   m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14],
                   m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15] };
}

/* a viewer at `eye` who looks along `fwd` (a unit vector, not straight up or down): x to his
 * right, y up, -z ahead */
static inline Mat4 mat4_look(Vec3 eye, Vec3 fwd, Vec3 up_hint) {
    const Vec3 right = vec3_norm(vec3_cross(fwd, up_hint)), up = vec3_cross(right, fwd);
    return (Mat4){ { right.x, up.x, -fwd.x, 0, right.y, up.y, -fwd.y, 0, right.z, up.z, -fwd.z, 0,
                     -vec3_dot(right, eye), -vec3_dot(up, eye), vec3_dot(fwd, eye), 1 } };
}

/* half_height: the tangent of half the angle of view from top to bottom; aspect: width / height */
static inline Mat4 mat4_perspective(float half_height, float aspect, float near_m, float far_m) {
    const float depth = near_m - far_m;
    return (Mat4){ { 1 / (half_height * aspect), 0, 0, 0, 0, 1 / half_height, 0, 0, 0, 0,
                     (far_m + near_m) / depth, -1, 0, 0, 2 * far_m * near_m / depth, 0 } };
}

/* everything within half_m to each side, and half_deep_m before and behind the viewer */
static inline Mat4 mat4_box(float half_m, float half_deep_m) {
    return (Mat4){ { 1 / half_m, 0, 0, 0, 0, 1 / half_m, 0, 0, 0, 0, -1 / half_deep_m, 0, 0, 0, 0,
                     1 } };
}
#endif
