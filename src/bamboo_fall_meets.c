/* What a falling part of a culm runs into: things that stand upright, and other parts. */
#include <math.h>

#include "bamboo_fall_parts.h"

#define KNOCK_MPS 0.35f /* a softer touch makes no sound */
#define ON_TOP_M 0.12f  /* so little under the end of a stump it lies on it */
#define FLAT 0.6f       /* m/m: what lies on a stump is no steeper */
#define WAKES_MPS 0.6f
#define OTHERS_MAX 64

typedef struct { /* two things that are in each other */
    Vec3 out;    /* unit, from the thing to the part */
    float deep_m;
    float closes_mps;
    Vec3 slides_m; /* the part against the thing, in this short step, but not along `out` */
} Touch;

typedef struct { /* mass times way */
    Vec3 stops;  /* what stops it, and friction: its speed changes by it */
    Vec3 shifts; /* what only sets it beside the other */
} Push;

static void add_culms(Falling *of, const Bamboo *bamboo);
static void add_solid(Falling *of, const Colliders *colliders);
static void add(Falling *of, const FallUpright *upright);
static void meet_upright(Falling *of, int32_t piece, const FallUpright *it, Bamboo *bamboo,
                         float dt_s);
static Vec2 axis_at(const Bamboo *bamboo, const FallUpright *it, float z);
static void lean_away(Bamboo *bamboo, const FallUpright *it, Vec3 at, const Push *push, float dt_s);
static Push push_of(const Touch *touch, float gives, float dt_s);
static void move(Falling *of, int32_t piece, float along, const Push *push);
static float gives_at(const Falling *of, int32_t piece, float along);
static Vec3 went(const Falling *of, int32_t piece, float along);
static void meet_pieces(Falling *a, Falling *b, const int32_t piece[2], Bamboo *bamboo, float dt_s);
static void nearest(const Vec3 a[2], const Vec3 b[2], float *s, float *t);

void fall_find_near(Falling *of, const Bamboo *bamboo, const Colliders *colliders,
                    const Vec3 *her) {
    of->near_count = 0;
    if (her) {
        add(of, &(FallUpright){ -1, { her->x, her->y }, her->z, her->z + 1.6f, 0.24f, 0.05f });
    }
    add_culms(of, bamboo);
    add_solid(of, colliders);
}

static void add_culms(Falling *of, const Bamboo *bamboo) {
    const float far_m = 6; /* the most that a top hangs over */
    const int32_t x0 = floor_to_i32((of->min.x - far_m) / BAMBOO_TILE_M);
    const int32_t x1 = floor_to_i32((of->max.x + far_m) / BAMBOO_TILE_M);
    const int32_t y1 = floor_to_i32((of->max.y + far_m) / BAMBOO_TILE_M);
    for (int32_t row = floor_to_i32((of->min.y - far_m) / BAMBOO_TILE_M); row <= y1; row++) {
        const BambooRun run = bamboo_run(bamboo, row, x0, x1);
        for (int32_t i = run.from; i < run.to; i++) {
            const BambooCulm *culm = &bamboo->culms[i];
            const bool is_own = of->part->on_stump && culm->seed == of->part->culm.seed;
            if (is_own || culm->collider == COLLIDER_NONE) {
                continue;
            }
            const float top_m = culm->cut_m > 0 ? culm->cut_m : culm->height_m;
            const float hangs_m = bamboo_aside_m(culm->height_m, top_m);
            const Vec2 top = { culm->x_m + hangs_m * bamboo->lean_x[i],
                               culm->y_m + hangs_m * bamboo->lean_y[i] };
            if (fmaxf(culm->x_m, top.x) < of->min.x || fminf(culm->x_m, top.x) > of->max.x ||
                fmaxf(culm->y_m, top.y) < of->min.y || fminf(culm->y_m, top.y) > of->max.y) {
                continue;
            }
            add(of, &(FallUpright){ i,
                                    { culm->x_m, culm->y_m },
                                    culm->ground_m,
                                    culm->ground_m + top_m,
                                    culm->radius_m,
                                    (culm->radius_m - BAMBOO_TIP_RADIUS_M) / culm->height_m });
        }
    }
}

/* ponytail: a wall is met as the round post that fits into it; ask shape_gap when culms fall on
 * houses */
static void add_solid(Falling *of, const Colliders *colliders) {
    const Vec2 middle = { (of->min.x + of->max.x) / 2, (of->min.y + of->max.y) / 2 };
    const Vec2 half = { (of->max.x - of->min.x) / 2, (of->max.y - of->min.y) / 2 };
    ColliderId near[OTHERS_MAX * 4];
    const int32_t count =
        colliders_query_circle(colliders, middle, vec2_len(half), near, OTHERS_MAX * 4);
    for (int32_t i = 0; i < count; i++) {
        const Collider *thing = colliders_get(colliders, near[i]);
        const Shape *shape = &thing->shape;
        if (!surface_is_hollow(&thing->surface) || thing->surface.is_trunk) {
            const float radius_m = shape->radius_m + fminf(shape->half_m.x, shape->half_m.y);
            add(of, &(FallUpright){ -1, shape->at, shape->z0, shape->z1, radius_m, 0 });
        }
    }
}

/* given as it stands in the world */
static void add(Falling *of, const FallUpright *upright) {
    if (of->near_count < FALL_NEAR) {
        FallUpright *to = &of->near[of->near_count++];
        *to = *upright;
        to->foot = vec2_sub(to->foot, (Vec2){ of->foot.x, of->foot.y });
        to->z0 -= of->foot.z;
        to->z1 -= of->foot.z;
    }
}

void fall_meet_uprights(Falling *of, Bamboo *bamboo, float dt_s) {
    for (int32_t k = 0; k < of->near_count; k++) {
        for (int32_t piece = 0; piece < FALL_PIECES; piece++) {
            meet_upright(of, piece, &of->near[k], bamboo, dt_s);
        }
    }
}

/* The way from the upright's axis to the piece, level, is even along the piece: the place where
 * they are nearest is found without a search. */
static void meet_upright(Falling *of, int32_t piece, const FallUpright *it, Bamboo *bamboo,
                         float dt_s) {
    const Vec3 a = of->part->at[piece], b = of->part->at[piece + 1];
    const float thick_m = of->radius_m[piece];
    if (fminf(a.z, b.z) > it->z1 + thick_m || fmaxf(a.z, b.z) < it->z0) {
        return;
    }
    const Vec2 from = vec2_sub((Vec2){ a.x, a.y }, axis_at(bamboo, it, a.z));
    const Vec2 by = vec2_sub(vec2_sub((Vec2){ b.x, b.y }, axis_at(bamboo, it, b.z)), from);
    const float way2 = vec2_dot(by, by);
    const float along = way2 > 1e-8f ? clampf(-vec2_dot(from, by) / way2, 0, 1) : 0;
    const Vec2 off = vec2_add(from, vec2_scale(by, along));
    const float off_m = vec2_len(off), z = lerpf(a.z, b.z, along);
    const float mine_m = lerpf(of->radius_m[piece], of->radius_m[piece + 1], along);
    const float reach_m = mine_m + it->radius_m - it->thinner * clampf(z - it->z0, 0, 100);
    if (off_m >= reach_m || off_m < 1e-6f || z - mine_m > it->z1) {
        return;
    }
    const Vec3 way = went(of, piece, along);
    Touch touch = { .out = { off.x / off_m, off.y / off_m, 0 }, .deep_m = reach_m - off_m };
    const bool is_flat = fabsf(b.z - a.z) < FLAT * vec2_len((Vec2){ b.x - a.x, b.y - a.y });
    if (is_flat && z - mine_m > it->z1 - ON_TOP_M) { /* it lies on the end of a stump */
        touch = (Touch){ .out = { 0, 0, 1 }, .deep_m = it->z1 + mine_m - z };
    }
    touch.closes_mps = -vec3_dot(way, touch.out) / dt_s;
    touch.slides_m = vec3_add(way, vec3_scale(touch.out, touch.closes_mps * dt_s));
    float theirs = 0;
    if (it->culm >= 0) {
        const float arm_m = bamboo_aside_m(bamboo->culms[it->culm].height_m, z - it->z0);
        theirs = arm_m * arm_m * bamboo->mobility[it->culm];
    }
    const Push push = push_of(&touch, gives_at(of, piece, along) + theirs, dt_s);
    move(of, piece, along, &push);
    const Vec3 at = { a.x + (b.x - a.x) * along, a.y + (b.y - a.y) * along, z };
    if (theirs > 0) {
        lean_away(bamboo, it, at, &push, dt_s);
    }
    if (touch.closes_mps > KNOCK_MPS && it->culm >= 0) {
        bamboo_note(bamboo, (BambooKnock){ .at_m = vec3_add(of->foot, at),
                                           .speed_mps = touch.closes_mps,
                                           .radius_m = reach_m / 2 });
    }
}

static Vec2 axis_at(const Bamboo *bamboo, const FallUpright *it, float z) {
    if (it->culm < 0) {
        return it->foot;
    }
    const float up_m = clampf(z, it->z0, it->z1) - it->z0;
    const float aside_m = bamboo_aside_m(bamboo->culms[it->culm].height_m, up_m);
    return (Vec2){ it->foot.x + aside_m * bamboo->lean_x[it->culm],
                   it->foot.y + aside_m * bamboo->lean_y[it->culm] };
}

static void lean_away(Bamboo *bamboo, const FallUpright *it, Vec3 at, const Push *push,
                      float dt_s) {
    const int32_t i = it->culm;
    const float turns =
        -bamboo_aside_m(bamboo->culms[i].height_m, at.z - it->z0) * bamboo->mobility[i];
    bamboo->lean_x[i] += turns * (push->stops.x + push->shifts.x);
    bamboo->lean_y[i] += turns * (push->stops.y + push->shifts.y);
    bamboo->rate_x[i] += turns * push->stops.x / dt_s;
    bamboo->rate_y[i] += turns * push->stops.y / dt_s;
}

/* What it came in by goes back at once. What was in the other before is set beside it slowly, and
 * gains no speed by it, or things that lie on each other would never be still. Friction holds as
 * far as the push allows. */
static Push push_of(const Touch *touch, float gives, float dt_s) {
    const float came_m = clampf(touch->closes_mps * dt_s, 0, touch->deep_m);
    const float shifts_m = fminf(touch->deep_m - came_m, FALL_PARTS_MPS * dt_s);
    const float slides_m = vec3_len(touch->slides_m);
    const float holds =
        slides_m > 1e-9f ? fminf(FALL_GRIP * (came_m + shifts_m) / slides_m, 1) / gives : 0;
    const Vec3 stops = vec3_scale(touch->out, came_m / gives);
    return (Push){ vec3_sub(stops, vec3_scale(touch->slides_m, holds)),
                   vec3_scale(touch->out, shifts_m / gives) };
}

static void move(Falling *of, int32_t piece, float along, const Push *push) {
    BambooPart *part = of->part;
    const Vec3 all = vec3_add(push->stops, push->shifts);
    for (int32_t i = 0; i < 2; i++) {
        const int32_t n = piece + i;
        const float share = (i == 0 ? 1 - along : along) / part->kg[n];
        part->at[n] = vec3_add(part->at[n], vec3_scale(all, share));
        of->before[n] = vec3_add(of->before[n], vec3_scale(push->shifts, share));
    }
}

/* 1/kg: how easily that place moves */
static float gives_at(const Falling *of, int32_t piece, float along) {
    const float *kg = of->part->kg;
    return (1 - along) * (1 - along) / kg[piece] + along * along / kg[piece + 1];
}

static Vec3 went(const Falling *of, int32_t piece, float along) {
    const BambooPart *part = of->part;
    return vec3_lerp(vec3_sub(part->at[piece], of->before[piece]),
                     vec3_sub(part->at[piece + 1], of->before[piece + 1]), along);
}

void fall_meet_each_other(Falling *a, Falling *b, Bamboo *bamboo, float dt_s) {
    const float near_m = (a->part->long_m + b->part->long_m) / 2 + 0.2f;
    const Vec3 apart = vec3_sub(b->foot, a->foot);
    for (int32_t k = 0; k < FALL_PIECES * FALL_PIECES; k++) {
        const int32_t piece[2] = { k / FALL_PIECES, k % FALL_PIECES };
        const Vec3 *of_a = &a->part->at[piece[0]], *of_b = &b->part->at[piece[1]];
        const Vec3 twice =
            vec3_sub(vec3_sub(vec3_add(of_a[0], of_a[1]), vec3_add(of_b[0], of_b[1])),
                     vec3_scale(apart, 2)); /* from middle to middle */
        if (vec3_dot(twice, twice) < 4 * near_m * near_m) {
            meet_pieces(a, b, piece, bamboo, dt_s);
        }
    }
}

static void meet_pieces(Falling *a, Falling *b, const int32_t piece[2], Bamboo *bamboo,
                        float dt_s) {
    const Vec3 apart = vec3_sub(b->foot, a->foot), *of_a = &a->part->at[piece[0]];
    const Vec3 of_b[2] = { vec3_add(b->part->at[piece[1]], apart),
                           vec3_add(b->part->at[piece[1] + 1], apart) };
    float s, t;
    nearest(of_a, of_b, &s, &t);
    const Vec3 at = vec3_lerp(of_a[0], of_a[1], s);
    const Vec3 off = vec3_sub(at, vec3_lerp(of_b[0], of_b[1], t));
    const float off_m = vec3_len(off);
    const float reach_m = lerpf(a->radius_m[piece[0]], a->radius_m[piece[0] + 1], s) +
                          lerpf(b->radius_m[piece[1]], b->radius_m[piece[1] + 1], t);
    if (off_m >= reach_m || off_m < 1e-6f) {
        return;
    }
    const bool b_moves = !b->part->is_asleep;
    Touch touch = { .out = vec3_scale(off, 1 / off_m), .deep_m = reach_m - off_m };
    Vec3 way = went(a, piece[0], s);
    way = b_moves ? vec3_sub(way, went(b, piece[1], t)) : way;
    touch.closes_mps = -vec3_dot(way, touch.out) / dt_s;
    touch.slides_m = vec3_add(way, vec3_scale(touch.out, touch.closes_mps * dt_s));
    const float gives = gives_at(a, piece[0], s) + (b_moves ? gives_at(b, piece[1], t) : 0);
    const Push push = push_of(&touch, gives, dt_s);
    move(a, piece[0], s, &push);
    if (b_moves) {
        const Push back = { vec3_scale(push.stops, -1), vec3_scale(push.shifts, -1) };
        move(b, piece[1], t, &back);
    } else if (touch.closes_mps > WAKES_MPS && b->part->waits_steps == 0) {
        b->part->is_asleep = false;
        b->part->still_steps = 0;
    }
    if (touch.closes_mps > KNOCK_MPS) {
        bamboo_note(bamboo, (BambooKnock){ .at_m = vec3_add(a->foot, at),
                                           .speed_mps = touch.closes_mps,
                                           .radius_m = reach_m / 2 });
    }
}

/* the shares along two pieces where they are nearest (Ericson, Real-Time Collision Detection) */
static void nearest(const Vec3 a[2], const Vec3 b[2], float *s, float *t) {
    const Vec3 u = vec3_sub(a[1], a[0]), v = vec3_sub(b[1], b[0]), w = vec3_sub(a[0], b[0]);
    const float uu = vec3_dot(u, u), vv = vec3_dot(v, v), uv = vec3_dot(u, v);
    const float uw = vec3_dot(u, w), vw = vec3_dot(v, w), det = uu * vv - uv * uv;
    *s = det > 1e-6f * uu * vv ? clampf((uv * vw - uw * vv) / det, 0, 1) : 0.5f;
    *t = clampf((uv * *s + vw) / vv, 0, 1);
    *s = clampf((uv * *t - uw) / uu, 0, 1);
}
