#include "blade_strike.h"

#include <float.h>

/* What steel gives back when it hits something hard; the thing's own share counts if it is less.
 * Not measured for a sword: it rings, and her arms take some of it. */
#define BLADE_RESTITUTION 0.5f
/* past 45 degrees the flat of the blade goes first, and nothing is cut */
#define HASUJI_BITES 0.7f
/* with less of its speed left than this a blow is over */
#define GOES_ON_WITH 0.5f

#define LEAST_MPS 1e-3f /* a blade that stands still: a stone that flies into it finds its mass */

#define TOUCH_M 2e-4f     /* the blade has arrived when it is this near */
#define DEEP_M 0.005f     /* the blade was in it before, not on it */
#define TOUCH_LATER 0.02f /* of a piece: closing in or leaving? */
#define TOUCH_ROUNDS 32
#define NEAREST_ROUNDS 14  /* halvings of 0.71 m: 0.04 mm */
#define BITE_STEP_M 0.003f /* the way through wood in pieces this long, at the tip */
#define MAX_THINGS 24      /* near the blade in one step */

typedef struct {
    Shape shape; /* where it was as the step began */
    Vec3 by;     /* how far it goes in the step */
    ColliderId collider;
    BodyId body;
    float restitution, cut_j_per_m2;
    bool passed;
} Thing;

typedef struct { /* the point of the blade nearest to a thing */
    float out;   /* 0 the base .. 1 the tip */
    float gap_m; /* below 0 inside */
    Vec3 normal;
} Nearest;

typedef struct {
    int32_t thing;
    float share;
    Nearest at;
} Touch;

static int32_t things_near(const BladeWay *way, const Colliders *colliders, const Bodies *bodies,
                           Thing *out);
static Thing thing_of_collider(const Colliders *c, ColliderId id);
static Thing thing_of_body(const Bodies *b, BodyId id);
static Touch first_touch(const BladeWay *way, float after, const Thing *things, int32_t count);
static Touch touch_of(const BladeWay *way, float after, const Thing *thing, int32_t number);
static float touch_in_piece(const Thing *thing, const BladeLine *from, const BladeLine *to,
                            Nearest *out);
static BladeLine line_at(const BladeWay *way, const Thing *thing, float share);
static Nearest nearest_on(const Shape *shape, const BladeLine *line);
static Vec3 across(const BladeLine *line, Vec3 normal);
static float gap_change(const Shape *shape, const BladeLine *line, float out);
static bool bites(const BladeWay *way, const Thing *thing, const Touch *touch);
static void bite(const BladeWay *way, const Thing *thing, float share, BladeStrike *strike);
static void note_through(BladeStrike *strike, const BladeThrough *cut);
static bool is_cut_into(const BladeWay *way, const Thing *thing, ColliderId inside);
static void forget_after(BladeStrike *strike);
static float width_inside(const Shape *shape, const BladeLine *line, Nearest deepest);
static float edge_of_inside(const Shape *shape, const BladeLine *line, float in, float out);
static void bounce(const BladeWay *way, const Thing *thing, const Touch *touch, BladeStrike *strike,
                   Bodies *bodies);
static void fly_on(Bodies *b, BodyId id, float left_s, const Colliders *colliders);

BladeStrike blade_strike(const BladeWay *way, ColliderId inside, const Colliders *colliders,
                         Bodies *bodies) {
    BladeStrike strike = { .share = 1,
                           .speed_left = 1,
                           .collider = COLLIDER_NONE,
                           .body = BODY_NONE,
                           .inside = COLLIDER_NONE };
    Thing things[MAX_THINGS];
    const int32_t count = things_near(way, colliders, bodies, things);
    float share = 0;
    for (int32_t i = 0; i < count && strike.kind != STRIKE_STUCK; i++) {
        if (inside != COLLIDER_NONE && is_cut_into(way, &things[i], inside)) {
            things[i].passed = true;
            bite(way, &things[i], 0, &strike);
        }
    }
    while (strike.kind != STRIKE_STUCK && strike.kind != STRIKE_THROWN) {
        const Touch touch = first_touch(way, share, things, count);
        if (touch.thing < 0 || touch.share >= strike.share) {
            break;
        }
        Thing *thing = &things[touch.thing];
        thing->passed = true;
        share = touch.share; /* what is cut next may stand beside it: both at once */
        strike.at = vec3_lerp(line_at(way, thing, touch.share).base,
                              line_at(way, thing, touch.share).tip, touch.at.out);
        strike.at = vec3_add(strike.at, vec3_scale(thing->by, touch.share));
        strike.normal = touch.at.normal;
        strike.collider = thing->collider;
        strike.body = thing->body;
        if (bites(way, thing, &touch)) {
            bite(way, thing, touch.share, &strike);
        } else {
            bounce(way, thing, &touch, &strike, bodies);
            if (strike.kind == STRIKE_KNOCKED) {
                fly_on(bodies, thing->body, (1 - share) * way->dt_s, colliders);
            }
        }
    }
    forget_after(&strike);
    return strike;
}

static bool is_cut_into(const BladeWay *way, const Thing *thing, ColliderId inside) {
    return thing->collider == inside ||
           (thing->cut_j_per_m2 > 0 && nearest_on(&thing->shape, &way->line[0]).gap_m < 0);
}

/* What stopped the blade may have done so before it was through another thing beside it. */
static void forget_after(BladeStrike *strike) {
    int32_t kept = 0;
    for (int32_t i = 0; i < strike->through_count; i++) {
        strike->through[kept] = strike->through[i];
        kept += strike->through[i].share <= strike->share;
    }
    strike->through_count = kept;
}

float blade_gap_m(const BladeLine *blade, const Colliders *colliders) {
    const Vec3 middle = vec3_lerp(blade->base, blade->tip, 0.5f);
    const float reach_m = 0.5f * vec3_len(vec3_sub(blade->tip, blade->base));
    ColliderId near[MAX_THINGS];
    const int32_t count = colliders
                              ? colliders_query_circle(colliders, (Vec2){ middle.x, middle.y },
                                                       reach_m, near, MAX_THINGS)
                              : 0;
    float gap_m = FLT_MAX;
    for (int32_t i = 0; i < count; i++) {
        gap_m = fminf(gap_m, nearest_on(&colliders_get(colliders, near[i])->shape, blade).gap_m);
    }
    return gap_m;
}

/* by their ids, colliders first: the order decides which of two that are touched at once counts */
static int32_t things_near(const BladeWay *way, const Colliders *colliders, const Bodies *bodies,
                           Thing *out) {
    const BladeLine *from = &way->line[0], *to = &way->line[CUT_PIECES];
    const Vec3 middle =
        vec3_lerp(vec3_lerp(from->base, from->tip, 0.5f), vec3_lerp(to->base, to->tip, 0.5f), 0.5f);
    float reach_m = 0;
    for (int32_t i = 0; i <= CUT_PIECES; i++) {
        reach_m = fmaxf(reach_m, vec3_len(vec3_sub(way->line[i].base, middle)));
        reach_m = fmaxf(reach_m, vec3_len(vec3_sub(way->line[i].tip, middle)));
    }
    int32_t count = 0;
    if (colliders) {
        ColliderId near[MAX_THINGS];
        const int32_t found = colliders_query_circle(colliders, (Vec2){ middle.x, middle.y },
                                                     reach_m, near, MAX_THINGS);
        while (count < found) {
            out[count] = thing_of_collider(colliders, near[count]);
            count++;
        }
    }
    /* ponytail: looks at every body; ask the pool's grid when there are thousands */
    for (BodyId id = 0; bodies && id < bodies->slot_end && count < MAX_THINGS; id++) {
        const uint8_t carried = bodies->flags[id] & (BODY_ALIVE | BODY_KINEMATIC);
        const float x = bodies->pos_x[id] - middle.x, y = bodies->pos_y[id] - middle.y;
        const float by_x = bodies->pos_x[id] - bodies->prev_x[id];
        const float by_y = bodies->pos_y[id] - bodies->prev_y[id];
        const float near_m = reach_m + bodies->radius_m[id] + fabsf(by_x) + fabsf(by_y);
        if (carried == BODY_ALIVE && x * x + y * y < near_m * near_m) {
            out[count++] = thing_of_body(bodies, id);
        }
    }
    return count;
}

static Thing thing_of_collider(const Colliders *c, ColliderId id) {
    const Collider *item = colliders_get(c, id);
    return (Thing){ .shape = item->shape,
                    .collider = id,
                    .body = BODY_NONE,
                    .restitution = item->surface.restitution,
                    .cut_j_per_m2 = item->surface.cut_j_per_m2 };
}

static Thing thing_of_body(const Bodies *b, BodyId id) {
    const Vec3 was = bodies_pos_at(b, id, 0);
    Shape shape = shape_ball(was, b->radius_m[id]);
    shape.z1 += b->shaft_m[id];
    return (Thing){ .shape = shape,
                    .by = vec3_sub(bodies_pos_at(b, id, 1), was),
                    .collider = COLLIDER_NONE,
                    .body = id,
                    .restitution = b->restitution[id] };
}

static Touch first_touch(const BladeWay *way, float after, const Thing *things, int32_t count) {
    Touch first = { .thing = -1, .share = 1 };
    for (int32_t i = 0; i < count; i++) {
        const Touch touch = touch_of(way, after, &things[i], i);
        first = touch.share < first.share ? touch : first;
    }
    return first;
}

/* with the one thing, which has that number; its share is 1 when the blade passes it by */
static Touch touch_of(const BladeWay *way, float after, const Thing *thing, int32_t number) {
    const int32_t piece0 = (int32_t)(after * CUT_PIECES);
    BladeLine from = line_at(way, thing, after);
    for (int32_t piece = piece0; piece < CUT_PIECES && !thing->passed; piece++) {
        const float begin = piece == piece0 ? after : (float)piece / CUT_PIECES;
        const float length = (float)(piece + 1) / CUT_PIECES - begin;
        const BladeLine to = line_at(way, thing, begin + length);
        Nearest at;
        const float part = touch_in_piece(thing, &from, &to, &at);
        if (part <= 1) {
            return (Touch){ number, begin + part * length, at };
        }
        from = to;
    }
    return (Touch){ .thing = -1, .share = 1 };
}

/* The part of the piece (0..1) after which the blade touches while closing in, or SHAPE_MISSED.
 * The thing is convex: a plane through its nearest point has all of the blade on its other side, so
 * nothing is touched before one end of the blade gets to the plane. From there with a new
 * plane; no step goes too far, however thin the thing is. */
static float touch_in_piece(const Thing *thing, const BladeLine *from, const BladeLine *to,
                            Nearest *out) {
    const Vec3 base_by = vec3_sub(to->base, from->base), tip_by = vec3_sub(to->tip, from->tip);
    float part = 0;
    for (int32_t i = 0; i < TOUCH_ROUNDS; i++) {
        const BladeLine line = { vec3_lerp(from->base, to->base, part),
                                 vec3_lerp(from->tip, to->tip, part) };
        const Nearest near = nearest_on(&thing->shape, &line);
        *out = near;
        if (near.gap_m <= TOUCH_M) {
            /* not by the normal: so near to an edge of the thing that is any of its two sides' */
            const float soon = fminf(part + TOUCH_LATER, 1);
            const BladeLine then = { vec3_lerp(from->base, to->base, soon),
                                     vec3_lerp(from->tip, to->tip, soon) };
            const bool closes = nearest_on(&thing->shape, &then).gap_m < near.gap_m;
            return closes && near.gap_m > -DEEP_M ? part : SHAPE_MISSED;
        }
        const float base_closes_m = -vec3_dot(base_by, near.normal);
        const float tip_closes_m = -vec3_dot(tip_by, near.normal);
        /* how far each end is from the plane */
        const float slope_m = vec3_dot(vec3_sub(line.tip, line.base), near.normal);
        const float base_gap_m = near.gap_m - near.out * slope_m;
        const float tip_gap_m = base_gap_m + slope_m;
        const float base_part = base_closes_m > 0 ? base_gap_m / base_closes_m : FLT_MAX;
        const float tip_part = tip_closes_m > 0 ? tip_gap_m / tip_closes_m : FLT_MAX;
        part += fminf(base_part, tip_part);
        if (part > 1) {
            return SHAPE_MISSED;
        }
    }
    return part;
}

/* the blade as the thing sees it, which is on its own way */
static BladeLine line_at(const BladeWay *way, const Thing *thing, float share) {
    const float at = share * CUT_PIECES;
    const int32_t piece = at < CUT_PIECES - 1 ? (int32_t)at : CUT_PIECES - 1;
    const BladeLine *from = &way->line[piece], *to = &way->line[piece + 1];
    const Vec3 gone = vec3_scale(thing->by, share);
    return (BladeLine){ vec3_sub(vec3_lerp(from->base, to->base, at - (float)piece), gone),
                        vec3_sub(vec3_lerp(from->tip, to->tip, at - (float)piece), gone) };
}

/* the gap along the blade is a convex function: it falls to its least and rises again */
static Nearest nearest_on(const Shape *shape, const BladeLine *line) {
    float low = 0, high = 1;
    if (gap_change(shape, line, 0) >= 0) {
        high = 0;
    } else if (gap_change(shape, line, 1) <= 0) {
        low = 1;
    }
    for (int32_t i = 0; i < NEAREST_ROUNDS && low < high; i++) {
        const float middle = 0.5f * (low + high);
        if (gap_change(shape, line, middle) < 0) {
            low = middle;
        } else {
            high = middle;
        }
    }
    const float out = 0.5f * (low + high);
    const ShapeGap at = shape_gap(shape, vec3_lerp(line->base, line->tip, out));
    const bool is_between = low > 0 && high < 1 && at.gap_m > 0;
    return (Nearest){ out, at.gap_m, is_between ? across(line, at.normal) : at.normal };
}

/* Between the ends of the blade the way to the nearest point is at right angles to it. Taken from
 * the points it is that only roughly once the gap is as small as the error in `out`. */
static Vec3 across(const BladeLine *line, Vec3 normal) {
    const Vec3 blade = vec3_norm(vec3_sub(line->tip, line->base));
    return vec3_norm(vec3_sub(normal, vec3_scale(blade, vec3_dot(normal, blade))));
}

/* towards the tip */
static float gap_change(const Shape *shape, const BladeLine *line, float out) {
    const ShapeGap at = shape_gap(shape, vec3_lerp(line->base, line->tip, out));
    return vec3_dot(at.normal, vec3_sub(line->tip, line->base));
}

static bool bites(const BladeWay *way, const Thing *thing, const Touch *touch) {
    return thing->cut_j_per_m2 > 0 && blade_hasuji(way, touch->share, touch->at.out) > HASUJI_BITES;
}

/* The edge goes through a thing it can cut from `share` of the step on, and pays for the area it
 * lays open, until it is out on the other side or its way ends. */
static void bite(const BladeWay *way, const Thing *thing, float share, BladeStrike *strike) {
    const float has_j = way->energy_j, had_paid_j = strike->energy_j;
    const float tip_m = vec3_len(vec3_sub(way->line[CUT_PIECES].tip, way->line[0].tip));
    const float piece = BITE_STEP_M / fmaxf(tip_m, BITE_STEP_M);
    const ColliderId was_inside = strike->inside; /* another beside it */
    BladeThrough cut = { .collider = thing->collider, .is_severed = true };
    strike->kind = STRIKE_THROUGH;
    strike->collider = strike->inside = thing->collider;
    BladeLine line = line_at(way, thing, share);
    Nearest deepest = nearest_on(&thing->shape, &line);
    float width_m = width_inside(&thing->shape, &line, deepest);
    strike->at = vec3_lerp(line.base, line.tip, deepest.out);
    strike->normal = deepest.normal;
    while (share < strike->share && !cut.is_out && strike->kind != STRIKE_STUCK) {
        const float next_share = fminf(share + piece, strike->share);
        const BladeLine next = line_at(way, thing, next_share);
        const Vec3 blade = vec3_norm(vec3_sub(next.tip, next.base));
        const Vec3 by = vec3_sub(vec3_lerp(next.base, next.tip, deepest.out),
                                 vec3_lerp(line.base, line.tip, deepest.out));
        const float width_before_m = width_m;
        deepest = nearest_on(&thing->shape, &next);
        width_m = width_inside(&thing->shape, &next, deepest);
        const Vec3 across = vec3_cross(by, blade);
        const float area_m2 = 0.5f * (width_before_m + width_m) * vec3_len(across);
        const float cost_j = thing->cut_j_per_m2 * area_m2 * (1 + way->blunt);
        if (strike->energy_j + cost_j >= has_j) {
            const float paid = cost_j > 0 ? (has_j - strike->energy_j) / cost_j : 0;
            strike->kind = STRIKE_STUCK;
            strike->share = lerpf(share, next_share, paid);
        }
        strike->energy_j = fminf(strike->energy_j + cost_j, has_j);
        share = next_share;
        line = next;
        cut.normal = vec3_scale(vec3_norm(across), across.z < 0 ? -1 : 1);
        cut.is_severed = cut.is_severed && shape_gap(&thing->shape, next.tip).gap_m >= 0;
        cut.is_out = deepest.gap_m >= 0 && strike->kind != STRIKE_STUCK;
    }
    strike->inside = cut.is_out ? was_inside : strike->inside;
    strike->speed_left = sqrtf(1 - strike->energy_j / has_j);
    cut.at = vec3_lerp(line.base, line.tip, deepest.out);
    cut.share = fminf(share, strike->share);
    cut.energy_j = strike->energy_j - had_paid_j;
    note_through(strike, &cut);
}

static void note_through(BladeStrike *strike, const BladeThrough *cut) {
    if (strike->through_count < BLADE_THROUGH_MAX) {
        strike->through[strike->through_count++] = *cut;
    }
}

/* metres of the blade that are in the shape */
static float width_inside(const Shape *shape, const BladeLine *line, Nearest deepest) {
    if (deepest.gap_m >= 0) {
        return 0;
    }
    const float from = edge_of_inside(shape, line, deepest.out, 0);
    const float to = edge_of_inside(shape, line, deepest.out, 1);
    return (to - from) * vec3_len(vec3_sub(line->tip, line->base));
}

/* between a place inside and the end `out` of the blade, which may be inside too */
static float edge_of_inside(const Shape *shape, const BladeLine *line, float in, float out) {
    if (shape_gap(shape, vec3_lerp(line->base, line->tip, out)).gap_m < 0) {
        return out;
    }
    for (int32_t i = 0; i < NEAREST_ROUNDS; i++) {
        const float middle = 0.5f * (in + out);
        if (shape_gap(shape, vec3_lerp(line->base, line->tip, middle)).gap_m < 0) {
            in = middle;
        } else {
            out = middle;
        }
    }
    return 0.5f * (in + out);
}

/* The impulse between the blade and the thing, along the line at right angles to both. The blade
 * keeps the way it goes along the surface. */
static void bounce(const BladeWay *way, const Thing *thing, const Touch *touch, BladeStrike *strike,
                   Bodies *bodies) {
    const float left = strike->speed_left, out = touch->at.out;
    const float has_j = way->energy_j * left * left;
    const Vec3 vel_base = vec3_scale(way->vel_base, left);
    const Vec3 vel_tip = vec3_scale(way->vel_tip, left);
    const Vec3 vel = vec3_lerp(vel_base, vel_tip, out), normal = touch->at.normal;
    const float speed = fmaxf(vec3_len(vel), LEAST_MPS);
    const bool is_loose = thing->body != BODY_NONE;
    Vec3 thing_vel = { 0, 0, 0 };
    float thing_per_kg = 0; /* 1 / its mass */
    if (is_loose) {
        thing_vel = (Vec3){ bodies->vel_x[thing->body], bodies->vel_y[thing->body],
                            bodies->vel_z[thing->body] };
        thing_per_kg = 1 / bodies->mass_kg[thing->body];
    }
    const float blade_per_kg = speed * speed / (2 * has_j);
    const float closing_mps = fmaxf(-vec3_dot(vec3_sub(vel, thing_vel), normal), 0);
    const float back = 1 + fminf(BLADE_RESTITUTION, thing->restitution);
    const Vec3 impulse_ns = vec3_scale(normal, back * closing_mps / (blade_per_kg + thing_per_kg));
    const Vec3 change = vec3_scale(impulse_ns, blade_per_kg);
    const Vec3 after = vec3_add(vel, change);
    const float goes_on = vec3_dot(after, vel) / (speed * speed);
    strike->energy_j += has_j * (1 - vec3_dot(after, after) / (speed * speed));
    if (is_loose) {
        bodies_put_back(bodies, thing->body, touch->share);
        bodies_apply_impulse(bodies, thing->body, vec3_scale(impulse_ns, -1));
    }
    if (is_loose && goes_on > GOES_ON_WITH) {
        strike->kind = STRIKE_KNOCKED;
        strike->speed_left = left * goes_on;
        strike->share = lerpf(touch->share, strike->share, goes_on);
        return;
    }
    /* about the same point as before: each end changes by its share of the speed */
    strike->kind = STRIKE_THROWN;
    strike->share = touch->share;
    strike->speed_left = 0;
    strike->vel_base = vec3_add(vel_base, vec3_scale(change, vec3_len(vel_base) / speed));
    strike->vel_tip = vec3_add(vel_tip, vec3_scale(change, vec3_len(vel_tip) / speed));
}

/* A body that was knocked away has the rest of the step to go, ahead of the blade. What it runs
 * into there stops it, and its next step does the rest. */
static void fly_on(Bodies *b, BodyId id, float left_s, const Colliders *colliders) {
    const Vec3 from = { b->pos_x[id], b->pos_y[id], b->pos_z[id] };
    const Vec3 by = { b->vel_x[id] * left_s, b->vel_y[id] * left_s, b->vel_z[id] * left_s };
    const ShapePath path = { from, by, b->radius_m[id] };
    ColliderHit hit;
    const bool stops = colliders && colliders_sweep(colliders, &path, b->shaft_m[id], &hit);
    const Vec3 at = vec3_add(from, vec3_scale(by, stops ? hit.share : 1));
    b->pos_x[id] = at.x;
    b->pos_y[id] = at.y;
    b->pos_z[id] = at.z;
}
