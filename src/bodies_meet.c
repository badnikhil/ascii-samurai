/* bodies_meet: bodies against each other. It runs before the bodies take their step, in this
 * order:
 *
 * 1. Neighbours. The search grid lists each body in the cells its path crosses this step.
 * 2. Hard contacts: two that touch and approach faster than BODIES_REST_SPEED_MPS collide.
 * 3. Contacts that last, also those with colliders: bodies_contacts.c.
 * 4. Meetings on the way. Each body's own step says where it will go; the earliest crossing of
 *    two ways is taken first: both are stepped to that time, collide, and look around anew.
 *
 * Neighbours are kept in the order of the awake list and of their ids, never in the order of the
 * grid, so the past of the grid does not matter. */
#include <float.h>
#include <stdlib.h>

#include "bodies_meetings.h"
#include "fnv.h"

#define PAIRS_PER_BODY 16 /* equal spheres packed as densely as they can be touch 6 each */
#define TOUCHES_PER_BODY 12
#define CELLS_PER_BODY 4
#define SPARE_CELLS 256
#define MAX_PATH_CELLS 16   /* 32 m; the rest of a faster body's path is not searched */
#define PATH_MARGIN_M 0.02f /* what the pushes of a step can add to a path */
#define MAX_CHAIN 16        /* rounds of hard contacts: how far a blow runs at one instant */
#define MAX_HITS_PER_PAIR 4 /* in one step, on average */
#define NEVER FLT_MAX
#define NONE (-1)

typedef struct { /* metres */
    float x0, y0, x1, y1, z0;
} PathBox;

static void find_neighbours(const StepContext *ctx);
static void refresh_cells(const StepContext *ctx, BodyId id);
static PathBox path_box(const StepContext *ctx, BodyId id);
static void list_neighbours(const StepContext *ctx, BodyId id);
static bool can_meet(const StepContext *ctx, BodyId a, BodyId other);
static void collide_touching(const StepContext *ctx);
static void collide(const StepContext *ctx, Pair pair, Vec3 normal, float now_s);
static void lean(Bodies *b, const Touch *t);
static float give_of(const Bodies *b, BodyId id, Vec3 way);
static void add_push(Bodies *b, BodyId id, Vec3 push_mps2);
static Vec3 accel_of(const Bodies *b, BodyId id);
static void rouse(const StepContext *ctx, BodyId id, float now_s);
static void list_new_neighbours(const StepContext *ctx, BodyId id);
static void mark_near_colliders(const StepContext *ctx, BodyId id);
static void collide_on_the_way(const StepContext *ctx);
static void refresh_hit_times(const StepContext *ctx);
static float hit_time_s(const StepContext *ctx, const Pair *pair);
static float next_turn_s(const BodyPath *path, float after_s);
static Vec3 path_at(const BodyPath *path, float at_s);
static const BodyPath *path_of(const StepContext *ctx, BodyId id);
static void step_until(const StepContext *ctx, BodyId id, float now_s);

bool meetings_init(Bodies *b) {
    BodyMeetings *m = calloc(1, sizeof *m);
    b->meetings = m;
    if (!m) {
        return false;
    }
    size_t n = (size_t)b->capacity;
    m->touch_capacity = b->capacity * TOUCHES_PER_BODY;
    m->pair_capacity = b->meet ? b->capacity * PAIRS_PER_BODY : 0;
    m->touches = calloc((size_t)m->touch_capacity, sizeof *m->touches);
    m->pairs = calloc((size_t)m->pair_capacity + 1, sizeof *m->pairs);
    m->movers = calloc(n + 1, sizeof *m->movers);
    m->involved = calloc(n, sizeof *m->involved);
    m->paths = calloc(b->meet ? n : 1, sizeof *m->paths);
    m->loads = calloc((size_t)m->touch_capacity, sizeof *m->loads);
    m->first_load = calloc(n, sizeof *m->first_load);
    bool has_grid = !b->meet || cell_grid_init(&b->near, b->capacity,
                                               b->capacity * CELLS_PER_BODY + SPARE_CELLS);
    for (size_t i = 0; m->first_load && i < n; i++) {
        m->first_load[i] = NONE;
    }
    return m->touches && m->pairs && m->movers && m->involved && m->paths && m->loads &&
           m->first_load && has_grid;
}

void meetings_shutdown(Bodies *b) {
    cell_grid_shutdown(&b->near);
    if (b->meetings) {
        free(b->meetings->touches);
        free(b->meetings->pairs);
        free(b->meetings->movers);
        free(b->meetings->involved);
        free(b->meetings->paths);
        free(b->meetings->loads);
        free(b->meetings->first_load);
        free(b->meetings);
    }
}

void meetings_forget(Bodies *b, BodyId id) {
    BodyMeetings *m = b->meetings;
    for (int32_t i = 0; i < m->load_count; i++) {
        if (m->loads[i].a == id || m->loads[i].key == id) {
            m->loads[i].press_ns = 0;
            m->loads[i].friction_ns = m->loads[i].roll_nms = (Vec3){ 0, 0, 0 };
        }
    }
}

/* everything else in the meetings is made anew every step */
uint32_t meetings_hash(uint32_t hash, const Bodies *b) {
    const BodyMeetings *m = b->meetings;
    for (int32_t i = 0; i < m->load_count; i++) {
        const Load *l = &m->loads[i];
        const float carried[] = { l->press_ns,      l->friction_ns.x, l->friction_ns.y,
                                  l->friction_ns.z, l->roll_nms.x,    l->roll_nms.y,
                                  l->roll_nms.z };
        hash = fnv1a_bytes(hash, &l->a, sizeof l->a);
        hash = fnv1a_bytes(hash, &l->key, sizeof l->key);
        hash = fnv1a_bytes(hash, carried, sizeof carried);
    }
    return hash;
}

void bodies_meet(const StepContext *ctx) {
    Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    m->pair_count = 0;
    if (b->meet && b->count > 1) {
        find_neighbours(ctx);
        collide_touching(ctx);
    }
    for (int32_t k = 0; ctx->colliders && k < b->awake_count; k++) {
        mark_near_colliders(ctx, b->awake[k]);
    }
    contacts_settle(ctx);
    if (m->pair_count > 0) {
        collide_on_the_way(ctx);
    }
}

/* the awake list grows while it is walked: a moving body wakes the sleepers it touches */
static void find_neighbours(const StepContext *ctx) {
    Bodies *b = ctx->bodies;
    for (int32_t k = 0; k < b->awake_count; k++) {
        refresh_cells(ctx, b->awake[k]);
    }
    for (int32_t k = 0; k < b->awake_count; k++) {
        list_neighbours(ctx, b->awake[k]);
    }
}

static void refresh_cells(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    PathBox path = path_box(ctx, id);
    CellSpan cells = cell_span(path.x0, path.y0, path.x1, path.y1);
    CellSpan here = cell_span(b->pos_x[id], b->pos_y[id], b->pos_x[id], b->pos_y[id]);
    cells.x0 = cells.x0 < here.x0 - MAX_PATH_CELLS ? here.x0 - MAX_PATH_CELLS : cells.x0;
    cells.y0 = cells.y0 < here.y0 - MAX_PATH_CELLS ? here.y0 - MAX_PATH_CELLS : cells.y0;
    cells.x1 = cells.x1 > here.x1 + MAX_PATH_CELLS ? here.x1 + MAX_PATH_CELLS : cells.x1;
    cells.y1 = cells.y1 > here.y1 + MAX_PATH_CELLS ? here.y1 + MAX_PATH_CELLS : cells.y1;
    if (!cell_span_equal(cells, b->near.boxes[id]) && !cell_grid_move(&b->near, id, cells)) {
        b->dropped_meetings++;
    }
}

static PathBox path_box(const StepContext *ctx, BodyId id) {
    const Bodies *b = ctx->bodies;
    float x = b->pos_x[id], y = b->pos_y[id], z = b->pos_z[id];
    float to_x = x + b->vel_x[id] * ctx->dt_s, to_y = y + b->vel_y[id] * ctx->dt_s;
    float to_z = z + b->vel_z[id] * ctx->dt_s;
    float reach_m = b->radius_m[id] + PATH_MARGIN_M;
    return (PathBox){ fminf(x, to_x) - reach_m, fminf(y, to_y) - reach_m, fmaxf(x, to_x) + reach_m,
                      fmaxf(y, to_y) + reach_m, fminf(z, to_z) - reach_m };
}

/* each pair once: a body that has listed its own neighbours is no longer listed by others */
static void list_neighbours(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    b->flags[id] |= BODY_SEARCHED;
    int32_t first = m->pair_count;
    bool moves = speed_of(b, id) > BODIES_SLEEP_SPEED_MPS;
    CellWalk walk = cell_walk(&b->near, b->near.boxes[id]);
    for (BodyId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        if ((b->flags[other] & BODY_SEARCHED) || !can_meet(ctx, id, other)) {
            continue;
        }
        if (moves && (b->flags[other] & BODY_ASLEEP) &&
            pair_gap(b, id, other).gap_m <= BODIES_TOUCH_M) {
            body_wake(b, other);
        }
        if (m->pair_count == m->pair_capacity) {
            b->dropped_meetings++;
            continue;
        }
        int32_t at = m->pair_count++;
        for (; at > first && m->pairs[at - 1].b > other; at--) {
            m->pairs[at] = m->pairs[at - 1];
        }
        m->pairs[at] = (Pair){ id, other, NEVER, false, false };
    }
}

static bool can_meet(const StepContext *ctx, BodyId a, BodyId other) {
    const Bodies *b = ctx->bodies;
    if (a == other || (b->flags[a] & b->flags[other] & BODY_KINEMATIC)) {
        return false;
    }
    Vec3 away = pair_offset(b, a, other);
    float relative_mps = vec3_len(vec3_sub(velocity_of(b, a), velocity_of(b, other)));
    float reach_m = PATH_MARGIN_M + (relative_mps + GRAVITY_MPS2 * ctx->dt_s) * ctx->dt_s;
    float centres_m = reach_m + b->radius_m[a] + b->radius_m[other];
    return away.x * away.x + away.y * away.y <= centres_m * centres_m &&
           pair_gap(b, a, other).gap_m <= reach_m;
}

static void collide_touching(const StepContext *ctx) {
    const Bodies *b = ctx->bodies;
    const BodyMeetings *m = b->meetings;
    bool passed_on = true;
    for (int32_t round = 0; round < MAX_CHAIN && passed_on; round++) {
        passed_on = false;
        for (int32_t i = 0; i < m->pair_count; i++) {
            ShapeGap at = pair_gap(b, m->pairs[i].a, m->pairs[i].b);
            if (at.gap_m <= BODIES_TOUCH_M &&
                approach_mps(b, &m->pairs[i], at.normal) > BODIES_REST_SPEED_MPS) {
                collide(ctx, m->pairs[i], at.normal, 0);
                passed_on = true;
            }
        }
    }
}

/* one impact, at the time now_s of the step */
static void collide(const StepContext *ctx, Pair pair, Vec3 normal, float now_s) {
    Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    float restitution = fminf(b->restitution[pair.a], b->restitution[pair.b]);
    float rebound_mps = restitution * approach_mps(b, &pair, normal);
    int32_t count = 1;
    Touch touches[3] = {
        { .a = pair.a,
          .b = pair.b,
          .normal = normal,
          .friction = fminf(b->friction[pair.a], b->friction[pair.b]),
          .rolling_resistance = BODY_ROLLING_RESISTANCE,
          .away_mps = rebound_mps > BODIES_REST_SPEED_MPS ? rebound_mps : 0 },
    };
    const BodyId both[] = { pair.a, pair.b };
    for (int32_t i = 0; i < 2; i++) {
        if (b->flags[both[i]] & BODY_ASLEEP) {
            body_wake(b, both[i]);
        }
        m->movers[both[i]] = mover_of(b, both[i]);
        if (bodies_is_grounded(b, both[i])) { /* and cannot be driven into the ground */
            touches[count++] = contact_with_ground(ctx, both[i]);
        }
    }
    bool is_blow = approach_mps(b, &pair, normal) > BODIES_REST_SPEED_MPS;
    contacts_relax(m, touches, count);
    for (int32_t i = 0; i < 2; i++) {
        mover_store(b, both[i], &m->movers[both[i]]);
        if (is_blow) { /* what it lay against no longer pushes it */
            b->push_x[both[i]] = b->push_y[both[i]] = b->push_z[both[i]] = 0;
        }
    }
    rouse(ctx, pair.a, now_s);
    rouse(ctx, pair.b, now_s);
    if (touches[0].away_mps == 0) {
        lean(b, &touches[0]);
    }
}

/* two that did not bounce lie against each other for the rest of the step: what would draw them
 * into each other is taken up by a push */
static void lean(Bodies *b, const Touch *t) {
    float give_a = give_of(b, t->a, t->normal),
          give_b = give_of(b, t->b, vec3_scale(t->normal, -1));
    float closing_mps2 = -vec3_dot(vec3_sub(accel_of(b, t->a), accel_of(b, t->b)), t->normal);
    if (closing_mps2 > 0 && give_a + give_b > 0) {
        Vec3 push_n = vec3_scale(t->normal, closing_mps2 / (give_a + give_b));
        add_push(b, t->a, vec3_scale(push_n, give_a));
        add_push(b, t->b, vec3_scale(push_n, -give_b));
    }
}

/* the inverse of the mass that resists a push that way; the ground behind it takes all of it */
static float give_of(const Bodies *b, BodyId id, Vec3 way) {
    return bodies_is_grounded(b, id) && way.z < 0 ? 0 : b->meetings->movers[id].inv_mass;
}

static void add_push(Bodies *b, BodyId id, Vec3 push_mps2) {
    b->push_x[id] += push_mps2.x;
    b->push_y[id] += push_mps2.y;
    b->push_z[id] += push_mps2.z;
}

/* of a body that has met another in this step */
static Vec3 accel_of(const Bodies *b, BodyId id) {
    if (b->flags[id] & BODY_KINEMATIC) {
        return (Vec3){ 0, 0, 0 };
    }
    float fall_mps2 = bodies_is_grounded(b, id) ? 0 : GRAVITY_MPS2;
    return (Vec3){ b->push_x[id], b->push_y[id], b->push_z[id] - fall_mps2 };
}

/* a body that was struck: what slept against it wakes, and its new path may meet others */
static void rouse(const StepContext *ctx, BodyId id, float now_s) {
    Bodies *b = ctx->bodies;
    int32_t woken = b->awake_count;
    b->still_s[id] = 0;
    for (BodyId next = id;; next = b->awake[woken++]) {
        body_mark_met(b, next);
        b->spent_s[next] = now_s;
        b->meetings->paths[next].count = 0;
        CellWalk walk = cell_walk(&b->near, b->near.boxes[next]);
        for (BodyId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
            if ((b->flags[other] & BODY_ASLEEP) &&
                pair_gap(b, next, other).gap_m <= BODIES_TOUCH_M) {
                body_wake(b, other);
            }
        }
        refresh_cells(ctx, next);
        list_new_neighbours(ctx, next);
        if (ctx->colliders) {
            mark_near_colliders(ctx, next);
        }
        if (woken == b->awake_count) {
            return;
        }
    }
}

static void list_new_neighbours(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    CellWalk walk = cell_walk(&b->near, b->near.boxes[id]);
    for (BodyId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        bool is_known = !can_meet(ctx, id, other);
        for (int32_t i = 0; i < m->pair_count && !is_known; i++) {
            const Pair *p = &m->pairs[i];
            is_known = (p->a == id && p->b == other) || (p->a == other && p->b == id);
        }
        if (is_known) {
            continue;
        }
        if (m->pair_count == m->pair_capacity) {
            b->dropped_meetings++;
            return;
        }
        m->pairs[m->pair_count++] = (Pair){ id, other, NEVER, false, false };
    }
}

static void mark_near_colliders(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    PathBox path = path_box(ctx, id);
    if (b->flags[id] & BODY_KINEMATIC) {
        return;
    }
    CellWalk walk = cell_walk(&ctx->colliders->grid, cell_span(path.x0, path.y0, path.x1, path.y1));
    for (ColliderId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        const Shape *s = &colliders_get(ctx->colliders, other)->shape;
        float reach_x = s->half_m.x + s->radius_m, reach_y = s->half_m.y + s->radius_m;
        float top_m = s->z1 + (s->round_ends ? s->radius_m : 0);
        if (s->at.x + reach_x >= path.x0 && s->at.x - reach_x <= path.x1 &&
            s->at.y + reach_y >= path.y0 && s->at.y - reach_y <= path.y1 && top_m >= path.z0) {
            b->flags[id] |= BODY_NEAR_COLLIDER;
            return;
        }
    }
}

static void collide_on_the_way(const StepContext *ctx) {
    Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    for (int32_t i = 0; i < m->pair_count; i++) {
        m->paths[m->pairs[i].a].count = m->paths[m->pairs[i].b].count = 0;
    }
    refresh_hit_times(ctx);
    for (int32_t hits = 0; hits < MAX_HITS_PER_PAIR * m->pair_count; hits++) {
        int32_t next = 0;
        for (int32_t i = 1; i < m->pair_count; i++) {
            next = m->pairs[i].hit_s < m->pairs[next].hit_s ? i : next;
        }
        Pair pair = m->pairs[next];
        if (pair.hit_s == NEVER) {
            return;
        }
        step_until(ctx, pair.a, pair.hit_s);
        step_until(ctx, pair.b, pair.hit_s);
        ShapeGap at = pair_gap(b, pair.a, pair.b);
        float closing_mps = approach_mps(b, &pair, at.normal);
        bool meets = at.gap_m <= BODIES_TOUCH_M && closing_mps > 0;
        if (meets) {
            collide(ctx, pair, at.normal, pair.hit_s);
        }
        /* a soft contact lasts, until another blow sets one of the two going */
        bool is_blow = meets && closing_mps > BODIES_REST_SPEED_MPS;
        m->pairs[next].rests = true;
        for (int32_t i = 0; i < m->pair_count && is_blow; i++) {
            Pair *p = &m->pairs[i];
            bool was_struck = p->a == pair.a || p->a == pair.b || p->b == pair.a || p->b == pair.b;
            p->rests = p->rests && !was_struck;
        }
        m->paths[pair.a].count = m->paths[pair.b].count = 0;
        refresh_hit_times(ctx);
    }
    b->dropped_meetings++;
}

/* for the pairs in which the path of one is out of date (count 0) */
static void refresh_hit_times(const StepContext *ctx) {
    BodyMeetings *m = ctx->bodies->meetings;
    for (int32_t i = 0; i < m->pair_count; i++) {
        Pair *p = &m->pairs[i];
        p->is_stale = m->paths[p->a].count == 0 || m->paths[p->b].count == 0;
    }
    for (int32_t i = 0; i < m->pair_count; i++) {
        Pair *p = &m->pairs[i];
        if (p->is_stale) {
            p->hit_s = hit_time_s(ctx, p);
        }
    }
}

/* both ways are straight between the times at which one of the two turns */
static float hit_time_s(const StepContext *ctx, const Pair *pair) {
    if (pair->rests) {
        return NEVER;
    }
    const BodyPath *path = path_of(ctx, pair->a), *other = path_of(ctx, pair->b);
    Shape shape = pair_shape(ctx->bodies, pair->a, pair->b);
    float from_s = fmaxf(path->at_s[0], other->at_s[0]);
    Vec3 from = vec3_sub(path_at(path, from_s), path_at(other, from_s));
    while (from_s < ctx->dt_s) {
        float to_s = fminf(next_turn_s(path, from_s), next_turn_s(other, from_s));
        Vec3 to = vec3_sub(path_at(path, to_s), path_at(other, to_s)), normal;
        ShapePath way = { from, vec3_sub(to, from), 0 };
        float share = shape_sweep(&shape, &way, &normal);
        if (share <= 1) {
            return lerpf(from_s, to_s, share);
        }
        from_s = to_s;
        from = to;
    }
    return NEVER;
}

static float next_turn_s(const BodyPath *path, float after_s) {
    int32_t i = 1;
    while (i < path->count - 1 && path->at_s[i] <= after_s) {
        i++;
    }
    return path->at_s[i];
}

static Vec3 path_at(const BodyPath *path, float at_s) {
    int32_t i = 1;
    while (i < path->count - 1 && path->at_s[i] < at_s) {
        i++;
    }
    float leg_s = path->at_s[i] - path->at_s[i - 1];
    float share = leg_s > 0 ? (at_s - path->at_s[i - 1]) / leg_s : 1;
    return vec3_lerp(path->pos[i - 1], path->pos[i], share);
}

static const BodyPath *path_of(const StepContext *ctx, BodyId id) {
    const Bodies *b = ctx->bodies;
    BodyPath *path = &b->meetings->paths[id];
    if (path->count > 0) {
        return path;
    }
    if (!(b->flags[id] & (BODY_ASLEEP | BODY_KINEMATIC))) {
        body_foresee(ctx, id, path);
        return path;
    }
    Vec3 from = { b->pos_x[id], b->pos_y[id], b->pos_z[id] };
    float spent_s = b->flags[id] & BODY_MET ? b->spent_s[id] : 0;
    Vec3 to = b->flags[id] & BODY_ASLEEP
                  ? from
                  : vec3_add(from, vec3_scale(velocity_of(b, id), ctx->dt_s - spent_s));
    *path = (BodyPath){ 2, { spent_s, ctx->dt_s }, { from, to } };
    return path;
}

static void step_until(const StepContext *ctx, BodyId id, float now_s) {
    Bodies *b = ctx->bodies;
    if (b->flags[id] & BODY_ASLEEP) {
        return;
    }
    body_mark_met(b, id);
    float duration_s = now_s - b->spent_s[id];
    if (duration_s <= 0) {
        return;
    }
    if (b->flags[id] & BODY_KINEMATIC) {
        body_carry_on(b, id, duration_s);
    } else {
        body_advance(ctx, id, duration_s);
    }
    b->spent_s[id] = now_s;
}
