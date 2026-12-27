/* cut: what a blade passed over in one step, and what it still has to give: for whoever is cut by
 * it.
 *
 * A step is CUT_PIECES sweeps one after the other, each a surface: the blade as a straight line at
 * the start and at the end of the piece, and in between every point of it goes straight on. The
 * edge between two pieces is the same numbers in both, so nothing slips through and nothing is
 * hit by both. Things that stand still are asked like this:
 *
 *     for (int32_t i = 0; i < cut->count; i++) {
 *         const CutSweep *sweep = &cut->sweep[i];
 *         const GroundRect cells = ground_clip(grid, cut_sweep_ground_bounds(sweep));
 *         ... for each stem that stands in them, from its foot to its top:
 *         const CutHit hit = cut_sweep_hit_segment(sweep, foot, top);
 *         if (hit.is_hit && cut_claim(cut, needs_j) >= needs_j) {
 *             ... it is cut hit.height_m above its foot
 *         }
 *     }
 *
 * The sweeps end where the blade really was at the end of the step: something solid that stopped it
 * was asked before. */
#ifndef CUT_H
#define CUT_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "ground.h"
#include "vec.h"

/* The blade turns by up to 32 degrees in a step. Over 8 the line between two places of the tip is
 * 2 mm off the arc it goes along. */
#define CUT_PIECES 4

typedef struct { /* the blade as a line */
    Vec3 base, tip;
} BladeLine;

typedef struct {                    /* the way of a blade through a step */
    BladeLine line[CUT_PIECES + 1]; /* at its start, at its end and evenly in between */
    Vec3 edge_from, edge_to;        /* the side that cuts: unit, at right angles to the blade */
    Vec3 vel_base, vel_tip;         /* m/s, over the ground */
    float energy_j;                 /* what it can give */
    float blunt; /* so much more of that a cut takes than with a keen edge (blade_edge.h) */
    float dt_s;
} BladeWay;

typedef struct {
    BladeLine from, to;
    Vec3 vel_base, vel_tip; /* m/s, over the ground */
    Vec3 edge;              /* as in BladeWay */
    float hasuji; /* the edge against the way the tip goes: 1 a clean cut, 0 a slap with the flat */
    Vec3 min, max; /* the box round it */
} CutSweep;

typedef struct {
    CutSweep sweep[CUT_PIECES]; /* in the order of time */
    int32_t count;              /* 0 when the edge cuts nothing in this step */
    float energy_j;             /* what the blade has to give in this step */
    float claimed_j;            /* and how much of that was taken: never more */
    float blunt;                /* as in BladeWay */
} BladeCut;

typedef struct {
    bool is_hit;
    float share;    /* of the sweep, 0..1: when */
    float height_m; /* above the lower end of what was hit */
} CutHit;

/* The blade after `share` of its way from one place to another: its lower end goes straight and it
 * turns evenly. */
BladeLine blade_line_between(const BladeLine *from, const BladeLine *to, float share);
/* line[] of the way between the two */
void blade_way_through(BladeWay *way, const BladeLine *from, const BladeLine *to);
/* the edge against the way of the point `out` of the blade (0 its lower end, 1 the tip) goes, at
 * `share` of the step: 1 a clean cut, 0 the flat first, below 0 the back */
float blade_hasuji(const BladeWay *way, float share, float out);
/* the sweeps of the whole way, nothing claimed yet */
void cut_along(BladeCut *cut, const BladeWay *way);

/* Takes up to `joules`, and what a dull edge needs beyond them, out of the blade and returns what
 * it got for the cut: less than asked, down to 0, when
 * the blade had no more: then the thing is not cut through. What is taken slows the blade from the
 * next step on. When all is gone it is stuck, or, slow as it is at both ends of a cut, where a step
 * has 1 J of the 100 in its middle, the cut just ends. */
float cut_claim(BladeCut *cut, float joules);

/* every ground cell the sweep passes over; what leans in from further away is up to the caller */
static inline GroundRect cut_sweep_ground_bounds(const CutSweep *s) {
    return ground_rect_covering((Vec2){ s->min.x, s->min.y }, (Vec2){ s->max.x, s->max.y });
}

typedef struct { /* the blade at both ends of a sweep on the ground plane, seen along a stem */
    Vec2 base0, tip0, base_by, tip_by; /* from the stem; `by`: how far each goes */
} CutPlan;

/* p from the stem that stands at `foot` and leans `lean` sideways per metre up */
static inline Vec2 cut_from_stem(Vec3 p, Vec3 foot, Vec2 lean) {
    const float up_m = p.z - foot.z;
    return (Vec2){ p.x - foot.x - lean.x * up_m, p.y - foot.y - lean.y * up_m };
}

static inline float cut_cross(Vec2 a, Vec2 b) {
    return a.x * b.y - a.y * b.x;
}

/* the height at which the blade is on the stem at `share` of the sweep; NAN when the stem is past
 * one of its ends */
static inline float cut_height_at(const CutSweep *s, const CutPlan *plan, float share) {
    const Vec2 base = vec2_add(plan->base0, vec2_scale(plan->base_by, share));
    const Vec2 tip = vec2_add(plan->tip0, vec2_scale(plan->tip_by, share));
    const Vec2 blade = vec2_sub(tip, base);
    const float out = -vec2_dot(base, blade) / vec2_dot(blade, blade);
    return out >= 0 && out <= 1 ? lerpf(lerpf(s->from.base.z, s->to.base.z, share),
                                        lerpf(s->from.tip.z, s->to.tip.z, share), out)
                                : NAN;
}

/* When and how high the blade passes through the stem from `foot` to `top`, which is higher than
 * `foot`; it may lean. Exact for the surface of the sweep; when the blade comes back over the stem,
 * the first time.
 *
 * Seen along the stem it is the point 0 on the ground. The line through the base B and the tip T,
 * both even in time t, runs through it when B(t) x T(t) = a t^2 + b t + c is 0. */
static inline CutHit cut_sweep_hit_segment(const CutSweep *s, Vec3 foot, Vec3 top) {
    const CutHit missed = { false, 0, 0 };
    const bool leans_east = foot.x < top.x, leans_north = foot.y < top.y;
    if ((leans_east ? top.x : foot.x) < s->min.x || (leans_east ? foot.x : top.x) > s->max.x ||
        (leans_north ? top.y : foot.y) < s->min.y || (leans_north ? foot.y : top.y) > s->max.y ||
        top.z < s->min.z || foot.z > s->max.z) {
        return missed;
    }
    const float per_m = 1 / (top.z - foot.z);
    const Vec2 lean = { (top.x - foot.x) * per_m, (top.y - foot.y) * per_m };
    const Vec2 base0 = cut_from_stem(s->from.base, foot, lean);
    const Vec2 tip0 = cut_from_stem(s->from.tip, foot, lean);
    const Vec2 base1 = cut_from_stem(s->to.base, foot, lean);
    const Vec2 tip1 = cut_from_stem(s->to.tip, foot, lean);
    const CutPlan plan = { base0, tip0, vec2_sub(base1, base0), vec2_sub(tip1, tip0) };
    /* The sign tells on which side of the line the stem is. The next sweep begins with the very
     * numbers this one ends with, so it counts in one of the two and never in both. */
    const float c = cut_cross(base0, tip0), end = cut_cross(base1, tip1);
    const bool rises = c < 0;
    const float a = cut_cross(plan.base_by, plan.tip_by), b = end - c - a;
    const float disc = b * b - 4 * a * c;
    const float root = copysignf(sqrtf(disc > 0 ? disc : 0), rises ? 1.0f : -1.0f);
    const bool passes = rises != (end < 0);
    if (!passes) { /* or it passes and comes back: both roots are inside */
        const bool nears = b * root > 0, leaves = (b + 2 * a) * root < 0;
        if (!nears || !leaves || disc <= 0) {
            return missed;
        }
    }
    /* of the two forms of a root the one that loses no digits */
    const float first = b * root > 0 ? -2 * c / (b + root) : (root - b) / (2 * a);
    float share = first, z = cut_height_at(s, &plan, first);
    if (!passes && !(z >= foot.z && z <= top.z)) {
        share = -(b + root) / (2 * a);
        z = cut_height_at(s, &plan, share);
    }
    return z >= foot.z && z <= top.z ? (CutHit){ true, share, z - foot.z } : missed;
}
#endif
