/* hero_shape: the few curves that her shapes are made of. */
#ifndef HERO_SHAPE_H
#define HERO_SHAPE_H
#include <stdint.h>

#include "solid_mesh.h"
#include "vec.h"

#define SHAPE_COUNT(array) ((int32_t)(sizeof(array) / sizeof((array)[0])))
#define SHAPE_RAD (PI_F / 180) /* of a degree */

/* 0 up to `from`, 1 from `to` on, smooth between; from > to runs the other way */
static inline float shape_smooth(float from, float to, float v) {
    const float t = clampf((v - from) / (to - from), 0, 1);
    return t * t * (3 - 2 * t);
}
/* 1 in the middle, 0.37 at `wide` from it */
static inline float shape_bell(float off, float wide) {
    return expf(-(off / wide) * (off / wide));
}
/* A table of measures: rows of `cols` numbers, the first of each the key, rising or falling. The
 * other numbers for `key`, smooth between the rows and constant past the ends. */
void shape_measure(const float *table, int32_t rows, int32_t cols, float key, float *out);
/* Catmull and Rom's curve from p[1] to p[2] */
Vec3 shape_curve(const Vec3 p[4], float t);
void shape_weights(float t, float out[4]); /* of its four points */
/* that curve through `count` points, t 0..1 from the first to the last */
Vec3 shape_way(const Vec3 *points, int32_t count, float t);
/* A ring across a pipe that runs along `along`: half its width along `side` (made square to
 * `along`) and half its thickness. Rings in the order of the pipe give a net with its outside out.
 */
MeshRing shape_ring(Vec3 middle, Vec3 along, Vec3 side, Vec2 half_m);
#endif
