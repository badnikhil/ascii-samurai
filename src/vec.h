/* vec: the two small vector types every module shares. Metres unless a name
 * says otherwise. */
#ifndef VEC_H
#define VEC_H
#include <stdint.h>

typedef struct {
    float x, y;
} Vec2;
typedef struct {
    float x, y, z;
} Vec3; /* x east, y north, z up */

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}
static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
/* floor to an integer; inline because floorf is a libm call per cell when SSE4.1 is not assumed */
static inline int32_t floor_to_int(float v) {
    int32_t whole = (int32_t)v;
    return whole - (v < (float)whole);
}
static inline Vec2 vec2_lerp(Vec2 a, Vec2 b, float t) {
    return (Vec2){ lerpf(a.x, b.x, t), lerpf(a.y, b.y, t) };
}
static inline Vec3 vec3_lerp(Vec3 a, Vec3 b, float t) {
    return (Vec3){ lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t) };
}
#endif
