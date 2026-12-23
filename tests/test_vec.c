#include "test_math.h"

#include <math.h>
#include <stdbool.h>

#include "check.h"
#include "hash.h"
#include "vec.h"

#define EPS 1e-6f
#define SAMPLES 1000
#define SALT_VEC 0x7EC5u

static int32_t test_lerpf_hits_ends_and_extrapolates(void);
static int32_t test_clampf_bounds_and_passes_nan(void);
static int32_t test_floor_to_i32_is_floor(void);
static int32_t test_vec2_add_sub_scale_values(void);
static int32_t test_vec2_dot_and_len_of_3_4(void);
static int32_t test_vec2_norm_is_unit_over_36_decades(void);
static int32_t test_vec2_norm_zero_nan_and_infinity(void);
static int32_t test_vec2_rot_quarter_turns(void);
static int32_t test_vec2_rot_keeps_length_and_composes(void);
static int32_t test_vec3_add_sub_scale_values(void);
static int32_t test_vec3_cross_is_right_handed(void);
static int32_t test_vec3_cross_identities(void);
static int32_t test_vec3_len_and_norm(void);
static int32_t test_lerp_midpoints(void);
static Vec2 sample_vec2(int32_t i);
static Vec3 sample_vec3(int32_t i);
static bool near(float a, float b, float tol);

int32_t test_vec_run(void) {
    return test_lerpf_hits_ends_and_extrapolates() + test_clampf_bounds_and_passes_nan() +
           test_floor_to_i32_is_floor() + test_vec2_add_sub_scale_values() +
           test_vec2_dot_and_len_of_3_4() + test_vec2_norm_is_unit_over_36_decades() +
           test_vec2_norm_zero_nan_and_infinity() + test_vec2_rot_quarter_turns() +
           test_vec2_rot_keeps_length_and_composes() + test_vec3_add_sub_scale_values() +
           test_vec3_cross_is_right_handed() + test_vec3_cross_identities() +
           test_vec3_len_and_norm() + test_lerp_midpoints();
}

static int32_t test_lerpf_hits_ends_and_extrapolates(void) {
    int32_t failures = 0;
    CHECK(lerpf(2, 6, 0) == 2 && lerpf(2, 6, 1) == 6, "lerpf returns the ends at t = 0 and 1");
    CHECK(lerpf(2, 6, 0.5f) == 4, "lerpf midpoint");
    CHECK(lerpf(2, 6, 2) == 10 && lerpf(2, 6, -1) == -2, "lerpf extrapolates outside 0..1");
    CHECK(isnan(lerpf(2, 6, NAN)) && isnan(lerpf(NAN, 6, 0.5f)), "lerpf passes NaN on");
    return failures;
}

static int32_t test_clampf_bounds_and_passes_nan(void) {
    int32_t failures = 0;
    CHECK(clampf(5, 0, 1) == 1 && clampf(-5, 0, 1) == 0, "clampf stops at both bounds");
    CHECK(clampf(0.3f, 0, 1) == 0.3f && clampf(0, 0, 1) == 0 && clampf(1, 0, 1) == 1,
          "clampf leaves the inside and the bounds alone");
    CHECK(clampf(INFINITY, 0, 1) == 1 && clampf(-INFINITY, 0, 1) == 0, "clampf bounds infinity");
    CHECK(isnan(clampf(NAN, 0, 1)), "clampf passes NaN on");
    return failures;
}

static int32_t test_floor_to_i32_is_floor(void) {
    int32_t failures = 0;
    CHECK(floor_to_i32(0.0f) == 0 && floor_to_i32(-0.0f) == 0 && floor_to_i32(0.99f) == 0,
          "0..1 -> 0");
    CHECK(floor_to_i32(-0.5f) == -1 && floor_to_i32(-1e-30f) == -1, "just below 0 -> -1");
    CHECK(floor_to_i32(-1.0f) == -1 && floor_to_i32(1.0f) == 1 && floor_to_i32(-7.0f) == -7,
          "whole numbers are their own floor");
    CHECK(floor_to_i32(123456.7f) == 123456 && floor_to_i32(-123456.7f) == -123457, "large values");
    CHECK(floor_to_i32(2147483520.0f) == 2147483520 && floor_to_i32(-2147483648.0f) == INT32_MIN,
          "the last floats an int32 can hold");
    bool matches_floorf = true;
    for (int32_t i = 0; i < 100000; i++) {
        float v = 2e6f * hash_unit(i, 7, SALT_VEC) - 1e6f;
        matches_floorf = matches_floorf && (float)floor_to_i32(v) == floorf(v);
    }
    CHECK(matches_floorf, "floor_to_i32 equals floorf for 100000 values in +-1e6");
    return failures;
}

static int32_t test_vec2_add_sub_scale_values(void) {
    int32_t failures = 0;
    Vec2 a = { 1.5f, -2 }, b = { 0.25f, 8 };
    Vec2 sum = vec2_add(a, b), diff = vec2_sub(a, b), twice = vec2_scale(a, 2);
    CHECK(sum.x == 1.75f && sum.y == 6, "vec2_add");
    CHECK(diff.x == 1.25f && diff.y == -10, "vec2_sub");
    CHECK(twice.x == 3 && twice.y == -4, "vec2_scale");
    Vec2 back = vec2_sub(vec2_add(a, b), b);
    CHECK(back.x == a.x && back.y == a.y, "vec2_sub undoes vec2_add");
    return failures;
}

static int32_t test_vec2_dot_and_len_of_3_4(void) {
    int32_t failures = 0;
    Vec2 east = { 1, 0 }, north = { 0, 1 }, v = { 3, 4 }, w = { -2, 0.5f };
    CHECK(vec2_dot(east, north) == 0, "perpendicular vectors have dot 0");
    CHECK(vec2_dot(v, v) == 25 && vec2_len(v) == 5, "3-4-5: dot with itself 25, length 5");
    CHECK(vec2_dot(v, w) == vec2_dot(w, v) && vec2_dot(v, w) == -4, "dot is symmetric");
    CHECK(vec2_len(vec2_scale(v, -3)) == 15, "length scales with |k|");
    CHECK(vec2_len((Vec2){ 0, 0 }) == 0, "the zero vector has length 0");
    return failures;
}

static int32_t test_vec2_norm_is_unit_over_36_decades(void) {
    int32_t failures = 0;
    bool unit = true, same_direction = true;
    for (int32_t i = 0; i < SAMPLES; i++) {
        float magnitude = powf(10.0f, -18.0f + 36.0f * (float)i / (SAMPLES - 1));
        float heading_rad = TAU_F * hash_unit(i, 0, SALT_VEC);
        Vec2 direction = { cosf(heading_rad), sinf(heading_rad) };
        Vec2 n = vec2_norm(vec2_scale(direction, magnitude));
        unit = unit && near(vec2_len(n), 1, 2 * EPS);
        same_direction =
            same_direction && near(n.x, direction.x, 2 * EPS) && near(n.y, direction.y, 2 * EPS);
    }
    CHECK(unit, "vec2_norm has length 1 for lengths from 1e-18 to 1e18");
    CHECK(same_direction, "vec2_norm keeps the direction");
    return failures;
}

static int32_t test_vec2_norm_zero_nan_and_infinity(void) {
    int32_t failures = 0;
    Vec2 zero = vec2_norm((Vec2){ 0, 0 });
    CHECK(zero.x == 0 && zero.y == 0, "vec2_norm of the zero vector is the zero vector");
    Vec2 nan = vec2_norm((Vec2){ NAN, 1 });
    CHECK(isnan(nan.x) && isnan(nan.y), "vec2_norm passes NaN on to both components");
    Vec2 inf = vec2_norm((Vec2){ INFINITY, 1 });
    CHECK(isnan(inf.x) && inf.y == 0, "an infinite component becomes NaN, the finite one 0");
    Vec2 huge = vec2_norm((Vec2){ 1e30f, 0 });
    CHECK(huge.x == 0 && huge.y == 0, "past 1.8e19 the squared length overflows: zero vector");
    Vec2 tiny = vec2_norm((Vec2){ 1e-30f, 0 });
    CHECK(tiny.x == 1e-30f && tiny.y == 0, "below 3.7e-23 the squared length is 0: unchanged");
    return failures;
}

static int32_t test_vec2_rot_quarter_turns(void) {
    int32_t failures = 0;
    Vec2 east = { 1, 0 };
    Vec2 north = vec2_rot(east, PI_F / 2), west = vec2_rot(east, PI_F);
    Vec2 south = vec2_rot(east, -PI_F / 2), same = vec2_rot(east, 0);
    CHECK(near(north.x, 0, EPS) && near(north.y, 1, EPS), "east turned +pi/2 is north");
    CHECK(near(west.x, -1, EPS) && near(west.y, 0, EPS), "east turned pi is west");
    CHECK(near(south.x, 0, EPS) && near(south.y, -1, EPS), "east turned -pi/2 is south");
    CHECK(same.x == 1 && same.y == 0, "a turn by 0 changes nothing");
    CHECK(near(TAU_F, 6.2831853f, EPS) && near(sinf(PI_F / 6), 0.5f, EPS), "PI_F and TAU_F");
    return failures;
}

static int32_t test_vec2_rot_keeps_length_and_composes(void) {
    int32_t failures = 0;
    bool same_length = true, composes = true, inverts = true;
    for (int32_t i = 0; i < SAMPLES; i++) {
        Vec2 v = sample_vec2(i);
        float first = TAU_F * hash_unit(i, 2, SALT_VEC), second = TAU_F * hash_unit(i, 3, SALT_VEC);
        float tol = 4 * EPS * (1 + vec2_len(v));
        Vec2 once = vec2_rot(v, first), twice = vec2_rot(once, second);
        Vec2 direct = vec2_rot(v, first + second), back = vec2_rot(once, -first);
        same_length = same_length && near(vec2_len(once), vec2_len(v), tol);
        composes = composes && near(twice.x, direct.x, tol) && near(twice.y, direct.y, tol);
        inverts = inverts && near(back.x, v.x, tol) && near(back.y, v.y, tol);
    }
    CHECK(same_length, "vec2_rot keeps the length");
    CHECK(composes, "two turns equal one turn by the sum of the angles");
    CHECK(inverts, "a turn by -angle undoes a turn by angle");
    return failures;
}

static int32_t test_vec3_add_sub_scale_values(void) {
    int32_t failures = 0;
    Vec3 a = { 1.5f, -2, 4 }, b = { 0.25f, 8, -1 };
    Vec3 sum = vec3_add(a, b), diff = vec3_sub(a, b), half = vec3_scale(a, 0.5f);
    CHECK(sum.x == 1.75f && sum.y == 6 && sum.z == 3, "vec3_add");
    CHECK(diff.x == 1.25f && diff.y == -10 && diff.z == 5, "vec3_sub");
    CHECK(half.x == 0.75f && half.y == -1 && half.z == 2, "vec3_scale");
    CHECK(vec3_dot(a, b) == 0.375f - 16 - 4, "vec3_dot");
    return failures;
}

static int32_t test_vec3_cross_is_right_handed(void) {
    int32_t failures = 0;
    Vec3 east = { 1, 0, 0 }, north = { 0, 1, 0 }, up = { 0, 0, 1 };
    Vec3 en = vec3_cross(east, north), nu = vec3_cross(north, up), ue = vec3_cross(up, east);
    CHECK(en.x == 0 && en.y == 0 && en.z == 1, "east x north = up");
    CHECK(nu.x == 1 && nu.y == 0 && nu.z == 0, "north x up = east");
    CHECK(ue.x == 0 && ue.y == 1 && ue.z == 0, "up x east = north");
    Vec3 rim_velocity = vec3_cross((Vec3){ 0, 0, 2 }, (Vec3){ 0.5f, 0, 0 });
    CHECK(rim_velocity.x == 0 && rim_velocity.y == 1 && rim_velocity.z == 0,
          "omega x r: 2 rad/s about up, 0.5 m east of the axis, moves north at 1 m/s");
    return failures;
}

static int32_t test_vec3_cross_identities(void) {
    int32_t failures = 0;
    bool antisymmetric = true, perpendicular = true, lagrange = true;
    for (int32_t i = 0; i < SAMPLES; i++) {
        Vec3 a = sample_vec3(i), b = sample_vec3(i + SAMPLES);
        Vec3 ab = vec3_cross(a, b), ba = vec3_cross(b, a);
        float scale = vec3_len(a) * vec3_len(b);
        antisymmetric = antisymmetric && ab.x == -ba.x && ab.y == -ba.y && ab.z == -ba.z;
        perpendicular = perpendicular && fabsf(vec3_dot(ab, a)) < 4 * EPS * scale * vec3_len(a) &&
                        fabsf(vec3_dot(ab, b)) < 4 * EPS * scale * vec3_len(b);
        float dot = vec3_dot(a, b);
        lagrange =
            lagrange && near(vec3_dot(ab, ab) + dot * dot, scale * scale, 8 * EPS * scale * scale);
    }
    CHECK(antisymmetric, "a x b = -(b x a)");
    CHECK(perpendicular, "a x b is perpendicular to a and to b");
    CHECK(lagrange, "|a x b|^2 + (a . b)^2 = |a|^2 |b|^2");
    Vec3 parallel = vec3_cross((Vec3){ 1, 2, 3 }, (Vec3){ 2, 4, 6 });
    CHECK(parallel.x == 0 && parallel.y == 0 && parallel.z == 0, "parallel vectors cross to 0");
    return failures;
}

static int32_t test_vec3_len_and_norm(void) {
    int32_t failures = 0;
    CHECK(vec3_len((Vec3){ 2, 3, 6 }) == 7, "2-3-6 has length 7");
    bool unit = true;
    for (int32_t i = 0; i < SAMPLES; i++) {
        unit = unit && near(vec3_len(vec3_norm(sample_vec3(i))), 1, 2 * EPS);
    }
    CHECK(unit, "vec3_norm has length 1");
    Vec3 n = vec3_norm((Vec3){ 0, 0, -4 }), zero = vec3_norm((Vec3){ 0, 0, 0 });
    CHECK(n.x == 0 && n.y == 0 && n.z == -1, "vec3_norm keeps the direction");
    CHECK(zero.x == 0 && zero.y == 0 && zero.z == 0, "vec3_norm of zero is zero");
    Vec3 nan = vec3_norm((Vec3){ 1, NAN, 1 });
    CHECK(isnan(nan.x) && isnan(nan.y) && isnan(nan.z), "vec3_norm passes NaN on");
    return failures;
}

static int32_t test_lerp_midpoints(void) {
    int32_t failures = 0;
    Vec2 mid2 = vec2_lerp((Vec2){ 0, 10 }, (Vec2){ 4, 20 }, 0.5f);
    Vec3 mid3 = vec3_lerp((Vec3){ 0, 10, -2 }, (Vec3){ 4, 20, 2 }, 0.25f);
    CHECK(mid2.x == 2 && mid2.y == 15, "vec2_lerp halfway");
    CHECK(mid3.x == 1 && mid3.y == 12.5f && mid3.z == -1, "vec3_lerp a quarter of the way");
    return failures;
}

/* components in -10..10, never the zero vector */
static Vec2 sample_vec2(int32_t i) {
    return (Vec2){ 20 * hash_unit(i, 0, SALT_VEC) - 10, 20 * hash_unit(i, 1, SALT_VEC) - 9.99f };
}

static Vec3 sample_vec3(int32_t i) {
    return (Vec3){ 20 * hash_unit(i, 4, SALT_VEC) - 10, 20 * hash_unit(i, 5, SALT_VEC) - 10,
                   20 * hash_unit(i, 6, SALT_VEC) - 9.99f };
}

static bool near(float a, float b, float tol) {
    return fabsf(a - b) <= tol;
}
