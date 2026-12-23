/* bodies_neighbours: which bodies and colliders are near enough to matter in this step. The search
 * grid lists each body in the cells its path crosses. The pairs are kept in the order of the awake
 * list and of the bodies' ids, never in the order of the grid, so the past of the grid does not
 * matter. */
#include "bodies_meetings.h"

#define MAX_PATH_CELLS 16   /* 32 m; the rest of a faster body's path is not searched */
#define PATH_MARGIN_M 0.02f /* what the pushes of a step can add to a path */

typedef struct { /* metres */
    float x0, y0, x1, y1, z0;
} PathBox;

static void refresh_cells(const StepContext *ctx, BodyId id);
static PathBox path_box(const StepContext *ctx, BodyId id);
static void list_neighbours(const StepContext *ctx, BodyId id);
static void add_pair(Bodies *b, int32_t first, Pair pair);
static void wake_if_touching(Bodies *b, BodyId id, BodyId other);
static void order_woken(Bodies *b, int32_t first);
static bool can_meet(const StepContext *ctx, BodyId a, BodyId other);
static bool may_turn(const StepContext *ctx, BodyId id);
static void list_new_neighbours(const StepContext *ctx, BodyId id);
static void mark_partners(Bodies *b, BodyId id, int32_t count, uint8_t mark);
static void mark_near_colliders(const StepContext *ctx, BodyId id);

/* what a body's path may meet; again after everything that changes the path */
void neighbours_look_ahead(const StepContext *ctx, BodyId id) {
    if (ctx->colliders) {
        mark_near_colliders(ctx, id);
    }
    if (ctx->bodies->meet) {
        refresh_cells(ctx, id);
    }
}

/* the awake list grows while it is walked: a moving body wakes the sleepers it touches */
void neighbours_list(const StepContext *ctx) {
    Bodies *b = ctx->bodies;
    const int32_t awake_before = b->awake_count;
    for (int32_t k = 0; k < b->awake_count; k++) {
        if (k >= awake_before) {
            neighbours_look_ahead(ctx, b->awake[k]);
        }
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

/* straight ahead, or all around when a collider may turn the body */
static PathBox path_box(const StepContext *ctx, BodyId id) {
    const Bodies *b = ctx->bodies;
    float x = b->pos_x[id], y = b->pos_y[id], z = b->pos_z[id];
    float by_x = b->vel_x[id] * ctx->dt_s, by_y = b->vel_y[id] * ctx->dt_s;
    float by_z = b->vel_z[id] * ctx->dt_s;
    float reach_m = b->radius_m[id] + PATH_MARGIN_M;
    if (b->flags[id] & BODY_NEAR_COLLIDER) {
        reach_m += speed_of(b, id) * ctx->dt_s;
    }
    /* PERF: not fminf and fmaxf, which are calls into libm here: with colliders in the world but
     * none near, a flying body costs 20 ns more than without any, instead of 28 */
    return (PathBox){ x + (by_x < 0 ? by_x : 0) - reach_m, y + (by_y < 0 ? by_y : 0) - reach_m,
                      x + (by_x > 0 ? by_x : 0) + reach_m, y + (by_y > 0 ? by_y : 0) + reach_m,
                      z + (by_z < 0 ? by_z : 0) - reach_m };
}

/* each pair once: a body that has listed its own neighbours is no longer listed by others */
static void list_neighbours(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    b->flags[id] |= BODY_SEARCHED;
    const int32_t first_pair = b->meetings->pair_count, first_woken = b->awake_count;
    /* what is carried never sleeps, so for it no speed is too low */
    bool moves = speed_of(b, id) > (b->flags[id] & BODY_KINEMATIC ? 0 : BODIES_SLEEP_SPEED_MPS);
    CellWalk walk = cell_walk(&b->near, b->near.boxes[id]);
    for (BodyId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        if ((b->flags[other] & BODY_SEARCHED) || !can_meet(ctx, id, other)) {
            continue;
        }
        add_pair(b, first_pair, (Pair){ id, other, NEVER, false, false, 0 });
        if (moves) {
            wake_if_touching(b, id, other);
        }
    }
    order_woken(b, first_woken);
}

/* in the order of the other's id among the pairs from `first` on */
static void add_pair(Bodies *b, int32_t first, Pair pair) {
    BodyMeetings *m = b->meetings;
    if (m->pair_count == m->pair_capacity) {
        b->dropped_meetings++;
        return;
    }
    int32_t at = m->pair_count++;
    for (; at > first && m->pairs[at - 1].b > pair.b; at--) {
        m->pairs[at] = m->pairs[at - 1];
    }
    m->pairs[at] = pair;
}

static void wake_if_touching(Bodies *b, BodyId id, BodyId other) {
    if ((b->flags[other] & BODY_ASLEEP) && pair_gap(b, id, other).gap_m <= BODIES_TOUCH_M) {
        body_wake(b, other);
    }
}

/* the awake list from `first` on, by id: they were found in the order of the grid */
static void order_woken(Bodies *b, int32_t first) {
    for (int32_t k = first + 1; k < b->awake_count; k++) {
        BodyId id = b->awake[k];
        int32_t at = k;
        for (; at > first && b->awake[at - 1] > id; at--) {
            b->awake[at] = b->awake[at - 1];
        }
        b->awake[at] = id;
    }
}

static bool can_meet(const StepContext *ctx, BodyId a, BodyId other) {
    const Bodies *b = ctx->bodies;
    if (a == other || (b->flags[a] & b->flags[other] & BODY_KINEMATIC)) {
        return false;
    }
    float relative_mps = vec3_len(vec3_sub(velocity_of(b, a), velocity_of(b, other)));
    float least_mps = GRAVITY_MPS2 * ctx->dt_s;
    float reach_m = PATH_MARGIN_M + (relative_mps + least_mps) * ctx->dt_s;
    float most_m = PATH_MARGIN_M + (speed_of(b, a) + speed_of(b, other) + least_mps) * ctx->dt_s;
    float centres_m = most_m + b->radius_m[a] + b->radius_m[other];
    Vec3 away = pair_offset(b, a, other);
    if (away.x * away.x + away.y * away.y > centres_m * centres_m) {
        return false;
    }
    float gap_m = pair_gap(b, a, other).gap_m;
    return gap_m <= reach_m || (gap_m <= most_m && (may_turn(ctx, a) || may_turn(ctx, other)));
}

/* whether the ground or a collider may turn it back within the step */
static bool may_turn(const StepContext *ctx, BodyId id) {
    const Bodies *b = ctx->bodies;
    float reach_m = speed_of(b, id) * ctx->dt_s + PATH_MARGIN_M;
    bool may_land = !bodies_is_grounded(b, id) &&
                    b->pos_z[id] - b->radius_m[id] - reach_m <=
                        terrain_highest_within(ctx->terrain, b->pos_x[id], b->pos_y[id], reach_m);
    return may_land || (b->flags[id] & BODY_NEAR_COLLIDER);
}

/* a body that was struck: what slept against it wakes, and its new path may meet others */
void neighbours_rouse(const StepContext *ctx, BodyId id, float now_s) {
    Bodies *b = ctx->bodies;
    int32_t woken = b->awake_count;
    b->still_s[id] = 0;
    for (BodyId next = id;; next = b->awake[woken++]) {
        const int32_t first_woken = b->awake_count;
        body_mark_met(b, next);
        b->spent_s[next] = now_s;
        b->meetings->paths[next].count = 0;
        CellWalk walk = cell_walk(&b->near, b->near.boxes[next]);
        for (BodyId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
            wake_if_touching(b, next, other);
        }
        order_woken(b, first_woken);
        neighbours_look_ahead(ctx, next);
        list_new_neighbours(ctx, next);
        if (woken == b->awake_count) {
            return;
        }
    }
}

/* PERF: those it already has a pair with are marked first; looking through the pairs for each body
 * near it instead, 200 stones that meet in one point took 320 ms in one step, now 70 */
static void list_new_neighbours(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    const int32_t first_pair = b->meetings->pair_count;
    mark_partners(b, id, first_pair, BODY_PARTNER);
    CellWalk walk = cell_walk(&b->near, b->near.boxes[id]);
    for (BodyId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        if (!(b->flags[other] & BODY_PARTNER) && can_meet(ctx, id, other)) {
            add_pair(b, first_pair, (Pair){ id, other, NEVER, false, false, 0 });
        }
    }
    mark_partners(b, id, first_pair, 0);
}

/* sets the partner flag of all that share one of the first `count` pairs with it, to `mark` */
static void mark_partners(Bodies *b, BodyId id, int32_t count, uint8_t mark) {
    for (int32_t i = 0; i < count; i++) {
        const Pair *p = &b->meetings->pairs[i];
        if (p->a == id || p->b == id) {
            uint8_t *flags = &b->flags[p->a == id ? p->b : p->a];
            *flags = (uint8_t)((*flags & ~BODY_PARTNER) | mark);
        }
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
