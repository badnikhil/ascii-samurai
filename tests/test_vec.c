#include <math.h>
#include <stdbool.h>

#include "check.h"
#include "hash.h"
#include "vec.h"

#define EPS 1e-6f
#define SAMPLES 1000
#define SALT_VEC 0x7EC5u

static Vec2 sample_vec2(int32_t i);
static Vec3 sample_vec3(int32_t i);
static bool near(float a, float b, float tol);

TEST(lerpf_hits_ends_and_extrapolates) {
    CHECK(lerpf(2, 6, 0) == 2);
    CHECK(lerpf(2, 6, 1) == 6);
    CHECK(lerpf(2, 6, 0.5f) == 4);
    CHECK(lerpf(2, 6, 2) == 10);
    CHECK(lerpf(2, 6, -1) == -2);
    CHECK(isnan(lerpf(2, 6, NAN)));
    CHECK(isnan(lerpf(NAN, 6, 0.5f)));
}

TEST(clampf_bounds_and_passes_nan) {
    CHECK(clampf(5, 0, 1) == 1);
    CHECK(clampf(-5, 0, 1) == 0);
    CHECK(clampf(0.3f, 0, 1) == 0.3f);
    CHECK(clampf(0, 0, 1) == 0);
    CHECK(clampf(1, 0, 1) == 1);
    CHECK(clampf(INFINITY, 0, 1) == 1);
    CHECK(clampf(-INFINITY, 0, 1) == 0);
    CHECK(isnan(clampf(NAN, 0, 1)));
}

TEST(floor_to_i32_is_floor) {
    CHECK(floor_to_i32(0.0f) == 0);
    CHECK(floor_to_i32(-0.0f) == 0);
    CHECK(floor_to_i32(0.99f) == 0);
    /* just below 0 -> -1 */
    CHECK(floor_to_i32(-0.5f) == -1);
    CHECK(floor_to_i32(-1e-30f) == -1);
    /* whole numbers are their own floor */
    CHECK(floor_to_i32(-1.0f) == -1);
    CHECK(floor_to_i32(1.0f) == 1);
    CHECK(floor_to_i32(-7.0f) == -7);
    CHECK(floor_to_i32(123456.7f) == 123456);
    CHECK(floor_to_i32(-123456.7f) == -123457);
    /* the last floats an int32 can hold */
    CHECK(floor_to_i32(2147483520.0f) == 2147483520);
    CHECK(floor_to_i32(-2147483648.0f) == INT32_MIN);
    bool matches_floorf = true;
    for (int32_t i = 0; i < 100000; i++) {
        float v = 2e6f * hash_unit(i, 7, SALT_VEC) - 1e6f;
        matches_floorf = matches_floorf && (float)floor_to_i32(v) == floorf(v);
    }
    /* floor_to_i32 equals floorf for 100000 values in +-1e6 */
    CHECK(matches_floorf);
}

TEST(vec2_add_sub_scale_values) {
    Vec2 a = { 1.5f, -2 }, b = { 0.25f, 8 };
    Vec2 sum = vec2_add(a, b), diff = vec2_sub(a, b), twice = vec2_scale(a, 2);
    CHECK(sum.x == 1.75f);
    CHECK(sum.y == 6);
    CHECK(diff.x == 1.25f);
    CHECK(diff.y == -10);
    CHECK(twice.x == 3);
    CHECK(twice.y == -4);
    Vec2 back = vec2_sub(vec2_add(a, b), b);
    /* vec2_sub undoes vec2_add */
    CHECK(back.x == a.x);
    CHECK(back.y == a.y);
}

TEST(vec2_dot_and_len_of_3_4) {
    Vec2 east = { 1, 0 }, north = { 0, 1 }, v = { 3, 4 }, w = { -2, 0.5f };
    /* perpendicular vectors have dot 0 */
    CHECK(vec2_dot(east, north) == 0);
    CHECK(vec2_dot(v, v) == 25);
    CHECK(vec2_len(v) == 5);
    CHECK(vec2_dot(v, w) == vec2_dot(w, v));
    CHECK(vec2_dot(v, w) == -4);
    /* length scales with |k| */
    CHECK(vec2_len(vec2_scale(v, -3)) == 15);
    CHECK(vec2_len((Vec2){ 0, 0 }) == 0);
}

TEST(vec2_norm_is_unit_over_36_decades) {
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
    /* vec2_norm has length 1 for lengths from 1e-18 to 1e18 */
    CHECK(unit);
    CHECK(same_direction);
}

TEST(vec2_norm_zero_nan_and_infinity) {
    Vec2 zero = vec2_norm((Vec2){ 0, 0 });
    CHECK(zero.x == 0);
    CHECK(zero.y == 0);
    Vec2 nan = vec2_norm((Vec2){ NAN, 1 });
    /* vec2_norm passes NaN on to both components */
    CHECK(isnan(nan.x));
    CHECK(isnan(nan.y));
    Vec2 inf = vec2_norm((Vec2){ INFINITY, 1 });
    /* an infinite component becomes NaN, the finite one 0 */
    CHECK(isnan(inf.x));
    CHECK(inf.y == 0);
    Vec2 huge = vec2_norm((Vec2){ 1e30f, 0 });
    /* past 1.8e19 the squared length overflows: zero vector */
    CHECK(huge.x == 0);
    CHECK(huge.y == 0);
    Vec2 tiny = vec2_norm((Vec2){ 1e-30f, 0 });
    /* below 3.7e-23 the squared length is 0: unchanged */
    CHECK(tiny.x == 1e-30f);
    CHECK(tiny.y == 0);
}

TEST(vec2_rot_quarter_turns) {
    Vec2 east = { 1, 0 };
    Vec2 north = vec2_rot(east, PI_F / 2), west = vec2_rot(east, PI_F);
    Vec2 south = vec2_rot(east, -PI_F / 2), same = vec2_rot(east, 0);
    /* east turned +pi/2 is north */
    CHECK_NEAR(north.x, 0, EPS);
    CHECK_NEAR(north.y, 1, EPS);
    /* east turned pi is west */
    CHECK_NEAR(west.x, -1, EPS);
    CHECK_NEAR(west.y, 0, EPS);
    /* east turned -pi/2 is south */
    CHECK_NEAR(south.x, 0, EPS);
    CHECK_NEAR(south.y, -1, EPS);
    CHECK(same.x == 1);
    CHECK(same.y == 0);
    CHECK_NEAR(TAU_F, 6.2831853f, EPS);
    CHECK_NEAR(sinf(PI_F / 6), 0.5f, EPS);
}

TEST(vec2_rot_keeps_length_and_composes) {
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
    CHECK(same_length);
    /* two turns equal one turn by the sum of the angles */
    CHECK(composes);
    /* a turn by -angle undoes a turn by angle */
    CHECK(inverts);
}

TEST(vec3_add_sub_scale_values) {
    Vec3 a = { 1.5f, -2, 4 }, b = { 0.25f, 8, -1 };
    Vec3 sum = vec3_add(a, b), diff = vec3_sub(a, b), half = vec3_scale(a, 0.5f);
    CHECK(sum.x == 1.75f);
    CHECK(sum.y == 6);
    CHECK(sum.z == 3);
    CHECK(diff.x == 1.25f);
    CHECK(diff.y == -10);
    CHECK(diff.z == 5);
    CHECK(half.x == 0.75f);
    CHECK(half.y == -1);
    CHECK(half.z == 2);
    CHECK(vec3_dot(a, b) == 0.375f - 16 - 4);
}

TEST(vec3_cross_is_right_handed) {
    Vec3 east = { 1, 0, 0 }, north = { 0, 1, 0 }, up = { 0, 0, 1 };
    Vec3 en = vec3_cross(east, north), nu = vec3_cross(north, up), ue = vec3_cross(up, east);
    /* east x north = up */
    CHECK(en.x == 0);
    CHECK(en.y == 0);
    CHECK(en.z == 1);
    /* north x up = east */
    CHECK(nu.x == 1);
    CHECK(nu.y == 0);
    CHECK(nu.z == 0);
    /* up x east = north */
    CHECK(ue.x == 0);
    CHECK(ue.y == 1);
    CHECK(ue.z == 0);
    Vec3 rim_velocity = vec3_cross((Vec3){ 0, 0, 2 }, (Vec3){ 0.5f, 0, 0 });
    /* omega x r: 2 rad/s about up, 0.5 m east of the axis, moves north at 1 m/s */
    CHECK(rim_velocity.x == 0);
    CHECK(rim_velocity.y == 1);
    CHECK(rim_velocity.z == 0);
}

TEST(vec3_cross_identities) {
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
    CHECK(antisymmetric);
    CHECK(perpendicular);
    /* |a x b|^2 + (a . b)^2 = |a|^2 |b|^2 */
    CHECK(lagrange);
    Vec3 parallel = vec3_cross((Vec3){ 1, 2, 3 }, (Vec3){ 2, 4, 6 });
    /* parallel vectors cross to 0 */
    CHECK(parallel.x == 0);
    CHECK(parallel.y == 0);
    CHECK(parallel.z == 0);
}

TEST(vec3_len_and_norm) {
    CHECK(vec3_len((Vec3){ 2, 3, 6 }) == 7);
    bool unit = true;
    for (int32_t i = 0; i < SAMPLES; i++) {
        unit = unit && near(vec3_len(vec3_norm(sample_vec3(i))), 1, 2 * EPS);
    }
    CHECK(unit);
    Vec3 n = vec3_norm((Vec3){ 0, 0, -4 }), zero = vec3_norm((Vec3){ 0, 0, 0 });
    CHECK(n.x == 0);
    CHECK(n.y == 0);
    CHECK(n.z == -1);
    CHECK(zero.x == 0);
    CHECK(zero.y == 0);
    CHECK(zero.z == 0);
    Vec3 nan = vec3_norm((Vec3){ 1, NAN, 1 });
    CHECK(isnan(nan.x));
    CHECK(isnan(nan.y));
    CHECK(isnan(nan.z));
}

TEST(lerp_midpoints) {
    Vec2 mid2 = vec2_lerp((Vec2){ 0, 10 }, (Vec2){ 4, 20 }, 0.5f);
    Vec3 mid3 = vec3_lerp((Vec3){ 0, 10, -2 }, (Vec3){ 4, 20, 2 }, 0.25f);
    CHECK(mid2.x == 2);
    CHECK(mid2.y == 15);
    CHECK(mid3.x == 1);
    CHECK(mid3.y == 12.5f);
    CHECK(mid3.z == -1);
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
