/* vec: the two small vector types every module shares, and the scalar helpers
 * that go with them. Metres unless a name says otherwise; angles in radians,
 * counter-clockwise positive, 0 = east. Everything is by value and inline.
 * NaN goes in, NaN comes out: nothing here hides one. */
#ifndef VEC_H
#define VEC_H
#include <math.h>
#include <stdint.h>

#define PI_F 3.14159265f
#define TAU_F (2.0f * PI_F)

typedef struct {
    float x, y;
} Vec2;
typedef struct {
    float x, y, z;
} Vec3; /* x east, y north, z up */

/* t outside 0..1 extrapolates */
static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}
/* needs lo <= hi; a NaN v is returned unchanged */
static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
/* floor as an integer without the libm call floorf costs below SSE4.1: one
 * convert and one compare. Exact for |v| < 2^31; beyond that, and for NaN, the
 * result is an unspecified integer (no trap). */
static inline int32_t floor_to_i32(float v) {
    int32_t truncated = (int32_t)v;
    return (int32_t)((uint32_t)truncated - (uint32_t)((float)truncated > v));
}

/* 0 up to lo, 1 from hi on, and no corner between */
static inline float smoothf(float lo, float hi, float v) {
    const float t = clampf((v - lo) / (hi - lo), 0, 1);
    return t * t * (3 - 2 * t);
}

static inline Vec2 vec2_add(Vec2 a, Vec2 b) {
    return (Vec2){ a.x + b.x, a.y + b.y };
}
static inline Vec2 vec2_sub(Vec2 a, Vec2 b) {
    return (Vec2){ a.x - b.x, a.y - b.y };
}
static inline Vec2 vec2_scale(Vec2 v, float k) {
    return (Vec2){ v.x * k, v.y * k };
}
static inline float vec2_dot(Vec2 a, Vec2 b) {
    return a.x * b.x + a.y * b.y;
}
/* squared length is vec2_dot(v, v): compare those and skip the root */
static inline float vec2_len(Vec2 v) {
    return sqrtf(vec2_dot(v, v));
}
/* unit vector; the zero vector stays zero. Exact for lengths between 1e-18 and
 * 1e18, where the squared length neither underflows nor overflows. */
static inline Vec2 vec2_norm(Vec2 v) {
    float len = vec2_len(v);
    return len == 0.0f ? v : vec2_scale(v, 1.0f / len);
}
/* turned counter-clockwise: east turned by pi/2 is north */
static inline Vec2 vec2_rot(Vec2 v, float angle_rad) {
    float c = cosf(angle_rad), s = sinf(angle_rad);
    return (Vec2){ v.x * c - v.y * s, v.x * s + v.y * c };
}
static inline Vec2 vec2_lerp(Vec2 a, Vec2 b, float t) {
    return (Vec2){ lerpf(a.x, b.x, t), lerpf(a.y, b.y, t) };
}

static inline Vec3 vec3_add(Vec3 a, Vec3 b) {
    return (Vec3){ a.x + b.x, a.y + b.y, a.z + b.z };
}
static inline Vec3 vec3_sub(Vec3 a, Vec3 b) {
    return (Vec3){ a.x - b.x, a.y - b.y, a.z - b.z };
}
static inline Vec3 vec3_scale(Vec3 v, float k) {
    return (Vec3){ v.x * k, v.y * k, v.z * k };
}
static inline float vec3_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
/* right-handed: east x north = up */
static inline Vec3 vec3_cross(Vec3 a, Vec3 b) {
    return (Vec3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
static inline float vec3_len(Vec3 v) {
    return sqrtf(vec3_dot(v, v));
}
/* as vec2_norm */
static inline Vec3 vec3_norm(Vec3 v) {
    float len = vec3_len(v);
    return len == 0.0f ? v : vec3_scale(v, 1.0f / len);
}
static inline Vec3 vec3_lerp(Vec3 a, Vec3 b, float t) {
    return (Vec3){ lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t) };
}
#endif
