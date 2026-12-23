/* shape: the solid forms things collide as, and how far a point is from one. A flat-ended shape
 * is a footprint (a rectangle grown by a radius: 0 x 0 for a round post, radius 0 for a wall)
 * standing from z0 to z1. A round-ended one is a ball drawn along an upright axis from z0 to z1.
 * A ball of radius r touches a shape when its centre is r away, and an upright capsule when its
 * lower end is r away from the shape lowered by the capsule's shaft.
 *
 * All shapes are convex, so along a straight path the gap is a convex function of the way:
 * Newton's method from outside never steps over the first contact, and once the gap stops
 * shrinking it never shrinks again. That is why shape_sweep misses nothing, however thin the
 * shape and long the path. */
#ifndef SHAPE_H
#define SHAPE_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

#define SHAPE_MISSED 2.0f /* what shape_sweep returns when the path meets nothing */
/* A contact is reported this deep. Things that rest against each other touch at depth 0, so they
 * do not hit each other again every step. */
#define SHAPE_SINK_M 2e-4f
#define SHAPE_CLOSE_M 2e-5f   /* the sweep has arrived when it is this near */
#define SHAPE_SHALLOW_M 1e-4f /* touching from the start, a path that sinks in less is along it */
#define SHAPE_SWEEP_MAX 16

typedef struct {
    Vec2 at;     /* the footprint's centre */
    Vec2 half_m; /* of the rectangle; 0 for a round-ended shape */
    float radius_m;
    float z0, z1;
    bool round_ends;
} Shape;

typedef struct { /* negative inside */
    float gap_m;
    Vec3 normal; /* unit, out of the shape */
} ShapeGap;

typedef struct { /* a ball's straight path */
    Vec3 from, by;
    float radius_m;
} ShapePath;

/* `foot` is the middle of the lower end */
static inline Shape shape_post(Vec3 foot, float radius_m, float height_m) {
    return (Shape){ { foot.x, foot.y }, { 0, 0 }, radius_m, foot.z, foot.z + height_m, false };
}

/* half_m: half its size east and north */
static inline Shape shape_wall(Vec3 foot, Vec2 half_m, float height_m) {
    return (Shape){ { foot.x, foot.y }, half_m, 0, foot.z, foot.z + height_m, false };
}

static inline Shape shape_ball(Vec3 centre, float radius_m) {
    return (Shape){ { centre.x, centre.y }, { 0, 0 }, radius_m, centre.z, centre.z, true };
}

/* on the ground plane; the normal's z is 0 */
static inline ShapeGap shape_footprint_gap(const Shape *s, Vec2 p) {
    float dx = p.x - s->at.x, dy = p.y - s->at.y;
    float past_x = fabsf(dx) - s->half_m.x, past_y = fabsf(dy) - s->half_m.y;
    if (past_x <= 0 && past_y <= 0) {
        bool leaves_east_west = past_x >= past_y;
        return leaves_east_west ? (ShapeGap){ past_x - s->radius_m, { copysignf(1, dx), 0, 0 } }
                                : (ShapeGap){ past_y - s->radius_m, { 0, copysignf(1, dy), 0 } };
    }
    past_x = fmaxf(past_x, 0);
    past_y = fmaxf(past_y, 0);
    float away_m = sqrtf(past_x * past_x + past_y * past_y);
    float per_m = away_m > 0 ? 1 / away_m : 0; /* 0 only by underflow */
    return (ShapeGap){ away_m - s->radius_m,
                       { copysignf(past_x, dx) * per_m, copysignf(past_y, dy) * per_m, 0 } };
}

static inline ShapeGap shape_gap(const Shape *s, Vec3 p) {
    if (s->round_ends) {
        Vec3 away = { p.x - s->at.x, p.y - s->at.y, p.z - clampf(p.z, s->z0, s->z1) };
        float away_m = vec3_len(away);
        Vec3 normal = away_m > 0 ? vec3_scale(away, 1 / away_m) : (Vec3){ 0, 0, 1 };
        return (ShapeGap){ away_m - s->radius_m, normal };
    }
    ShapeGap side = shape_footprint_gap(s, (Vec2){ p.x, p.y });
    float above_m = p.z - s->z1, below_m = s->z0 - p.z;
    ShapeGap end = above_m >= below_m ? (ShapeGap){ above_m, { 0, 0, 1 } }
                                      : (ShapeGap){ below_m, { 0, 0, -1 } };
    if (side.gap_m <= 0 || end.gap_m <= 0) {
        return side.gap_m >= end.gap_m ? side : end;
    }
    float away_m = sqrtf(side.gap_m * side.gap_m + end.gap_m * end.gap_m);
    Vec3 away = vec3_add(vec3_scale(side.normal, side.gap_m), vec3_scale(end.normal, end.gap_m));
    return (ShapeGap){ away_m, vec3_scale(away, 1 / away_m) };
}

/* the shape as the lower end of an upright capsule meets it */
static inline Shape shape_lowered(Shape s, float shaft_m) {
    s.z0 -= shaft_m;
    return s;
}

/* the share of the path (0..1) after which the ball touches the shape while closing in on it, or
 * SHAPE_MISSED */
static inline float shape_sweep(const Shape *s, const ShapePath *path, Vec3 *out_normal) {
    float share = 0;
    for (int32_t i = 0; i < SHAPE_SWEEP_MAX; i++) {
        ShapeGap at = shape_gap(s, vec3_add(path->from, vec3_scale(path->by, share)));
        float gap_m = at.gap_m - path->radius_m + SHAPE_SINK_M;
        float closing_m = -vec3_dot(path->by, at.normal); /* over the whole path */
        if (closing_m <= 0) {
            return SHAPE_MISSED;
        }
        *out_normal = at.normal;
        if (gap_m <= SHAPE_CLOSE_M) {
            return i == 0 && closing_m < SHAPE_SHALLOW_M ? SHAPE_MISSED : share;
        }
        share += gap_m / closing_m;
        if (share > 1) {
            return SHAPE_MISSED;
        }
    }
    return share;
}
#endif
