#include "fight_shapes.h"

#include <float.h>

#include "hero_sword.h"

#define HAT_SAMPLES 24
#define LAP_ROOM_M 0.10f /* nearer than that the cloth is over both, and lets nothing in */
#define LAP_LEAST 0.25f
#define ROUNDING_M 0.001f /* nearest_shares is not exact for lines almost side by side */
/* of a woman of STATURE_M under her clothes, the larger ones in proportion */
static const float RADIUS_M[SOLID_COUNT] = {
    [SOLID_HEAD] = 0.090f,      [SOLID_BELLY] = 0.110f,     [SOLID_BREAST] = 0.105f,
    [SOLID_SHOULDERS] = 0.055f, [SOLID_LAP] = 0.070f,       [SOLID_ARM] = 0.040f,
    [SOLID_ARM + 1] = 0.040f,   [SOLID_FOREARM] = 0.032f,   [SOLID_FOREARM + 1] = 0.032f,
    [SOLID_THIGH] = 0.070f,     [SOLID_THIGH + 1] = 0.070f, [SOLID_SHANK] = 0.045f,
    [SOLID_SHANK + 1] = 0.045f,
};

const uint8_t SOLID_ENDS[SOLID_COUNT][2] = {
    [SOLID_HEAD] = { JOINT_HEAD, JOINT_HEAD },
    [SOLID_BELLY] = { JOINT_PELVIS, JOINT_WAIST },
    [SOLID_BREAST] = { JOINT_WAIST, JOINT_NECK },
    [SOLID_SHOULDERS] = { JOINT_SHOULDER, JOINT_SHOULDER + 1 },
    [SOLID_ARM] = { JOINT_SHOULDER, JOINT_ELBOW },
    [SOLID_ARM + 1] = { JOINT_SHOULDER + 1, JOINT_ELBOW + 1 },
    [SOLID_FOREARM] = { JOINT_ELBOW, JOINT_WRIST },
    [SOLID_FOREARM + 1] = { JOINT_ELBOW + 1, JOINT_WRIST + 1 },
    [SOLID_LAP] = { JOINT_PELVIS, JOINT_PELVIS }, /* and down between the thighs: lap_of */
    [SOLID_THIGH] = { JOINT_HIP, JOINT_KNEE },
    [SOLID_THIGH + 1] = { JOINT_HIP + 1, JOINT_KNEE + 1 },
    [SOLID_SHANK] = { JOINT_KNEE, JOINT_ANKLE },
    [SOLID_SHANK + 1] = { JOINT_KNEE + 1, JOINT_ANKLE + 1 },
};

static void enclose(BodyShape *shape);
static Vec3 hat_base(const BodyShape *body);
static float hat_ball_m(const BodyShape *body);

BladeShape blade_shape(const KatanaPose *pose, float long_m) {
    BladeShape blade = { .edge = pose->axes.up, .flat = pose->axes.left, .long_m = long_m };
    const float larger = long_m / BLADE_M;
    for (int32_t i = 0; i <= BLADE_PIECES; i++) {
        const float along_m = long_m * (float)i / BLADE_PIECES;
        blade.at[i] = vec3_add(
            pose->guard,
            vec3_add(vec3_scale(pose->axes.fwd, along_m),
                     vec3_scale(pose->axes.up, larger * katana_curve_m(along_m / larger))));
    }
    for (int32_t i = 1; i < BLADE_PIECES; i++) {
        const Vec3 straight =
            vec3_lerp(blade.at[0], blade.at[BLADE_PIECES], (float)i / BLADE_PIECES);
        blade.bends_m = fmaxf(blade.bends_m, vec3_len(vec3_sub(blade.at[i], straight)));
    }
    return blade;
}

static Rounded rounded(const Skeleton *body, const Vec3 *was, int32_t a, int32_t b, float radius_m,
                       float dt_s) {
    Rounded part = { body->joint[a], body->joint[b], { 0, 0, 0 }, { 0, 0, 0 }, radius_m };
    if (was) {
        part.a_mps = vec3_scale(vec3_sub(part.a, was[a]), 1 / dt_s);
        part.b_mps = vec3_scale(vec3_sub(part.b, was[b]), 1 / dt_s);
    }
    return part;
}

/* From between the hips down to where the thighs are so far apart that a blade has room there. */
static Rounded lap_of(const Rounded *thigh, float radius_m) {
    const float needs_m = 2 * radius_m + LAP_ROOM_M;
    const float at_hips_m = vec3_len(vec3_sub(thigh[0].a, thigh[1].a)),
                at_knees_m = vec3_len(vec3_sub(thigh[0].b, thigh[1].b));
    const float opens_m = at_knees_m - at_hips_m;
    const float down = opens_m > 1e-3f ? (needs_m - at_hips_m) / opens_m : 1;
    const float share = clampf(down, LAP_LEAST, 1);
    Rounded lap = { .radius_m = radius_m };
    lap.a = vec3_lerp(thigh[0].a, thigh[1].a, 0.5f);
    lap.a_mps = vec3_lerp(thigh[0].a_mps, thigh[1].a_mps, 0.5f);
    lap.b = vec3_lerp(lap.a, vec3_lerp(thigh[0].b, thigh[1].b, 0.5f), share);
    lap.b_mps = vec3_lerp(lap.a_mps, vec3_lerp(thigh[0].b_mps, thigh[1].b_mps, 0.5f), share);
    return lap;
}

BodyShape body_shape(const Skeleton *body, const Vec3 was[JOINT_COUNT], const BodyBuild *build,
                     float hat_radius_m, float hat_apex_m, float dt_s) {
    const float larger = build->hip_m / HIP_HEIGHT_M;
    BodyShape shape = { .hat_radius_m = hat_radius_m, .hat_deep_m = hat_apex_m };
    for (int32_t i = 0; i < SOLID_COUNT; i++) {
        shape.part[i] =
            rounded(body, was, SOLID_ENDS[i][0], SOLID_ENDS[i][1], RADIUS_M[i] * larger, dt_s);
    }
    shape.part[SOLID_LAP] = lap_of(&shape.part[SOLID_THIGH], shape.part[SOLID_LAP].radius_m);
    /* the breast ends under the shoulders, not at the neck */
    Rounded *breast = &shape.part[SOLID_BREAST];
    breast->b = vec3_lerp(breast->a, breast->b, 0.75f);
    breast->b_mps = vec3_lerp(breast->a_mps, breast->b_mps, 0.75f);
    shape.hat_axis = body->head.up;
    shape.hat_apex = vec3_add(body->joint[JOINT_HEAD], vec3_scale(body->head.up, hat_apex_m));
    shape.hat_mps = shape.part[SOLID_HEAD].a_mps;
    enclose(&shape);
    return shape;
}

static void enclose(BodyShape *shape) {
    float reach_m = 0, fastest_sq = 0;
    shape->middle = shape->part[SOLID_BELLY].a;
    for (int32_t i = 0; i < SOLID_COUNT; i++) {
        const Rounded *part = &shape->part[i];
        const Vec3 a = vec3_sub(part->a, shape->middle), b = vec3_sub(part->b, shape->middle);
        const float far_sq = fmaxf(vec3_dot(a, a), vec3_dot(b, b));
        reach_m = fmaxf(reach_m, sqrtf(far_sq) + part->radius_m);
        fastest_sq = fmaxf(fastest_sq, fmaxf(vec3_dot(part->a_mps, part->a_mps),
                                             vec3_dot(part->b_mps, part->b_mps)));
    }
    const Vec3 base = hat_base(shape);
    shape->reach_m = fmaxf(reach_m, vec3_len(vec3_sub(base, shape->middle)) + hat_ball_m(shape));
    shape->fastest_mps = sqrtf(fastest_sq);
}

/* the cone lies in the ball round the middle of its base */
static Vec3 hat_base(const BodyShape *body) {
    return vec3_add(body->hat_apex, vec3_scale(body->hat_axis, -body->hat_deep_m));
}

static float hat_ball_m(const BodyShape *body) {
    return fmaxf(body->hat_radius_m, body->hat_deep_m);
}

void nearest_shares(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float *s, float *t) {
    const Vec3 u = vec3_sub(b, a), v = vec3_sub(d, c), w = vec3_sub(a, c);
    const float uu = vec3_dot(u, u), vv = vec3_dot(v, v), uv = vec3_dot(u, v);
    const float uw = vec3_dot(u, w), vw = vec3_dot(v, w);
    const float det = uu * vv - uv * uv;
    *s = det > 1e-7f * uu * vv ? clampf((uv * vw - vv * uw) / det, 0, 1) : 0.5f;
    *t = vv > 1e-12f ? clampf((uv * *s + vw) / vv, 0, 1) : 0;
    *s = uu > 1e-12f ? clampf((uv * *t - uw) / uu, 0, 1) : 0;
}

/* how far its surface is from its middle line that way */
static float blade_half(const BladeShape *blade, Vec3 way) {
    return BLADE_HALF_HIGH_M * fabsf(vec3_dot(blade->edge, way)) + BLADE_HALF_THICK_M;
}

/* PERF: a sphere round each lets nearly everything through that is near so long a thing. First the
 * spheres, then the straight line from the guard to the tip. */
bool blade_misses(const BladeShape *blade, Vec3 a, Vec3 b, float radius_m, float gap_m) {
    const Vec3 guard = blade->at[0], tip = blade->at[BLADE_PIECES];
    const Vec3 between = vec3_sub(vec3_lerp(guard, tip, 0.5f), vec3_lerp(a, b, 0.5f));
    const float off_m =
        radius_m + gap_m + blade->bends_m + BLADE_HALF_HIGH_M + BLADE_HALF_THICK_M + ROUNDING_M;
    const float reach_m =
        0.5f * (vec3_len(vec3_sub(tip, guard)) + vec3_len(vec3_sub(b, a))) + off_m;
    if (vec3_dot(between, between) > reach_m * reach_m) {
        return true;
    }
    float s, t;
    nearest_shares(guard, tip, a, b, &s, &t);
    const Vec3 way = vec3_sub(vec3_lerp(guard, tip, s), vec3_lerp(a, b, t));
    return vec3_dot(way, way) > off_m * off_m;
}

bool blade_misses_blade(const BladeShape *blade, const BladeShape *other, float gap_m) {
    return blade_misses(blade, other->at[0], other->at[BLADE_PIECES],
                        other->bends_m + BLADE_HALF_HIGH_M + BLADE_HALF_THICK_M, gap_m);
}

bool blade_misses_body(const BladeShape *blade, const BodyShape *body, float gap_m) {
    return blade_misses(blade, body->middle, body->middle, body->reach_m, gap_m);
}

bool blade_misses_hat(const BladeShape *blade, const BodyShape *body, float gap_m) {
    const Vec3 base = hat_base(body);
    return body->hat_radius_m <= 0 || blade_misses(blade, base, base, hat_ball_m(body), gap_m);
}

BladeGap blade_to_blade(const BladeShape *blade, int32_t piece, const BladeShape *other,
                        int32_t other_piece) {
    float s, t;
    const Vec3 *a = &blade->at[piece], *b = &other->at[other_piece];
    nearest_shares(a[0], a[1], b[0], b[1], &s, &t);
    const Vec3 on = vec3_lerp(a[0], a[1], s), there = vec3_lerp(b[0], b[1], t);
    const Vec3 way = vec3_sub(on, there);
    BladeGap gap = { .apart_m = vec3_len(way),
                     .along = ((float)piece + s) * blade->long_m / BLADE_PIECES,
                     .over = ((float)other_piece + t) * other->long_m / BLADE_PIECES,
                     .is_inside = s > 0 && s < 1 && t > 0 && t < 1 };
    gap.normal = gap.apart_m > 1e-6f ? vec3_scale(way, 1 / gap.apart_m) : blade->flat;
    const float half_m = blade_half(blade, gap.normal), other_m = blade_half(other, gap.normal);
    gap.gap_m = gap.apart_m - half_m - other_m;
    gap.at = vec3_add(there, vec3_scale(gap.normal, other_m + 0.5f * gap.gap_m));
    return gap;
}

BladeGap blade_to_part(const BladeShape *blade, int32_t piece, const Rounded *part) {
    float s, t;
    const Vec3 *a = &blade->at[piece];
    nearest_shares(a[0], a[1], part->a, part->b, &s, &t);
    const Vec3 on = vec3_lerp(a[0], a[1], s), there = vec3_lerp(part->a, part->b, t);
    const Vec3 way = vec3_sub(on, there);
    BladeGap gap = { .apart_m = vec3_len(way),
                     .along = ((float)piece + s) * blade->long_m / BLADE_PIECES,
                     .over = t,
                     .other_mps = vec3_lerp(part->a_mps, part->b_mps, t),
                     .is_inside = true };
    gap.normal = gap.apart_m > 1e-6f ? vec3_scale(way, 1 / gap.apart_m) : blade->flat;
    gap.gap_m = gap.apart_m - part->radius_m - blade_half(blade, gap.normal);
    gap.at = vec3_add(there, vec3_scale(gap.normal, part->radius_m + 0.5f * gap.gap_m));
    return gap;
}

static Vec3 blade_free_way(Vec3 axis) { /* any way across it */
    return vec3_norm(
        vec3_cross(axis, fabsf(axis.x) < 0.7f ? (Vec3){ 1, 0, 0 } : (Vec3){ 0, 1, 0 }));
}

/* The solid cone from the apex down to the rim: how far outside, and the way out. */
static float out_of_cone(const BodyShape *body, Vec3 p, Vec3 *way) {
    const Vec3 off = vec3_sub(p, body->hat_apex);
    const float down_m = -vec3_dot(off, body->hat_axis);
    const Vec3 aside = vec3_add(off, vec3_scale(body->hat_axis, down_m));
    const float out_m = vec3_len(aside);
    const Vec3 outward =
        out_m > 1e-6f ? vec3_scale(aside, 1 / out_m) : blade_free_way(body->hat_axis);
    const float slant_m =
        sqrtf(body->hat_radius_m * body->hat_radius_m + body->hat_deep_m * body->hat_deep_m);
    /* in the plane of the axis and p: the slope from (0, 0) to (radius, deep), then the base */
    const float c = body->hat_radius_m / slant_m, s = body->hat_deep_m / slant_m;
    const float along_m = clampf(out_m * c + down_m * s, 0, slant_m);
    const float slope_out = out_m - along_m * c, slope_down = down_m - along_m * s;
    const float slope_m = hypotf(slope_out, slope_down);
    const float base_out = out_m - fminf(out_m, body->hat_radius_m);
    const float base_down = down_m - body->hat_deep_m, base_m = hypotf(base_out, base_down);
    const bool is_in = down_m > 0 && down_m < body->hat_deep_m &&
                       out_m * body->hat_deep_m < down_m * body->hat_radius_m;
    const bool by_slope = slope_m <= base_m;
    float way_out = by_slope ? slope_out : base_out, way_down = by_slope ? slope_down : base_down;
    const float far_m = by_slope ? slope_m : base_m, sign = is_in ? -1.0f : 1.0f;
    if (far_m > 1e-6f) {
        way_out *= sign / far_m;
        way_down *= sign / far_m;
    } else {
        way_out = by_slope ? s : 0;
        way_down = by_slope ? -c : 1;
    }
    *way = vec3_add(vec3_scale(outward, way_out), vec3_scale(body->hat_axis, -way_down));
    return sign * far_m;
}

BladeGap blade_to_hat(const BladeShape *blade, const BodyShape *body) {
    BladeGap best = { .gap_m = FLT_MAX };
    if (body->hat_radius_m <= 0) {
        return best;
    }
    for (int32_t i = 0; i <= HAT_SAMPLES; i++) {
        const float at = (float)i / HAT_SAMPLES * BLADE_PIECES;
        const int32_t piece = i == HAT_SAMPLES ? BLADE_PIECES - 1 : (int32_t)at;
        const Vec3 p = vec3_lerp(blade->at[piece], blade->at[piece + 1], at - (float)piece);
        Vec3 way;
        const float out_m = out_of_cone(body, p, &way);
        const float gap_m = out_m - blade_half(blade, way);
        if (gap_m < best.gap_m) {
            best = (BladeGap){ .gap_m = gap_m,
                               .apart_m = out_m,
                               .at = vec3_sub(p, vec3_scale(way, out_m)),
                               .normal = way,
                               .other_mps = body->hat_mps,
                               .along = at / BLADE_PIECES * blade->long_m,
                               .is_inside = true };
        }
    }
    return best;
}
