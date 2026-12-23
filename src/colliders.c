#include "colliders.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"

#define ENTRIES_PER_COLLIDER 4 /* on average; a long wall takes one per 2 m */

static bool shape_is_sound(const Shape *s);
static bool surface_is_sound(const SurfaceProps *surface);
static CellSpan cells_of(const Shape *s);
static uint32_t collider_hash(uint32_t hash, ColliderId id, const Collider *item);

bool colliders_init(Colliders *c, int32_t capacity) {
    assert(c && capacity > 0);
    *c = (Colliders){ .capacity = capacity };
    c->items = calloc((size_t)capacity, sizeof *c->items);
    c->free_ids = calloc((size_t)capacity, sizeof *c->free_ids);
    if (!c->items || !c->free_ids ||
        !cell_grid_init(&c->grid, capacity, capacity * ENTRIES_PER_COLLIDER)) {
        fprintf(stderr, "colliders: cannot allocate room for %d\n", capacity);
        colliders_shutdown(c);
        return false;
    }
    return true;
}

void colliders_shutdown(Colliders *c) {
    cell_grid_shutdown(&c->grid);
    free(c->free_ids);
    free(c->items);
    *c = (Colliders){ 0 };
}

ColliderId colliders_add(Colliders *c, const Shape *shape, const SurfaceProps *surface) {
    if (!shape_is_sound(shape) || !surface_is_sound(surface)) {
        return COLLIDER_NONE;
    }
    if (c->count == c->capacity) {
        c->dropped_adds++;
        return COLLIDER_NONE;
    }
    ColliderId id = c->free_count > 0 ? c->free_ids[c->free_count - 1] : c->id_end;
    if (!cell_grid_move(&c->grid, id, cells_of(shape))) {
        c->dropped_adds++;
        return COLLIDER_NONE;
    }
    if (c->free_count > 0) {
        c->free_count--;
    } else {
        c->id_end++;
    }
    c->items[id] = (Collider){ .shape = *shape, .surface = *surface, .alive = true };
    c->count++;
    c->changes++;
    return id;
}

ColliderId colliders_add_prop(Colliders *c, const Shape *shape, const SurfaceProps *surface) {
    ColliderId id = colliders_add(c, shape, surface);
    if (id != COLLIDER_NONE) {
        c->items[id].is_prop = true;
    }
    return id;
}

void colliders_remove(Colliders *c, ColliderId id) {
    assert(id >= 0 && id < c->id_end && c->items[id].alive);
    cell_grid_remove(&c->grid, id);
    c->items[id].alive = false;
    c->free_ids[c->free_count++] = id;
    c->count--;
    c->changes++;
}

int32_t colliders_query_circle(const Colliders *c, Vec2 at, float radius_m, ColliderId *out,
                               int32_t max) {
    int32_t found = 0;
    CellWalk walk = cell_walk(
        &c->grid, cell_span(at.x - radius_m, at.y - radius_m, at.x + radius_m, at.y + radius_m));
    for (ColliderId id; (id = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        if (shape_footprint_gap(&c->items[id].shape, at).gap_m > radius_m) {
            continue;
        }
        if (found == max && (max == 0 || id > out[max - 1])) {
            continue;
        }
        int32_t k = found < max ? found++ : max - 1;
        for (; k > 0 && out[k - 1] > id; k--) {
            out[k] = out[k - 1];
        }
        out[k] = id;
    }
    return found;
}

bool colliders_sweep(const Colliders *c, const ShapePath *path, float shaft_m, ColliderHit *out) {
    Vec3 to = vec3_add(path->from, path->by);
    float r = path->radius_m;
    CellWalk walk = cell_walk(
        &c->grid, cell_span(fminf(path->from.x, to.x) - r, fminf(path->from.y, to.y) - r,
                            fmaxf(path->from.x, to.x) + r, fmaxf(path->from.y, to.y) + r));
    *out = (ColliderHit){ COLLIDER_NONE, SHAPE_MISSED, { 0, 0, 0 } };
    for (ColliderId id; (id = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        Shape shape = shape_lowered(c->items[id].shape, shaft_m);
        Vec3 normal;
        float share = shape_sweep(&shape, path, &normal);
        bool starts_inside = share == 0 && shape_gap(&shape, path->from).gap_m < 0;
        bool nearer = share < out->share || (share == out->share && id < out->id);
        if (share <= 1 && nearer && !starts_inside) {
            *out = (ColliderHit){ id, share, normal };
        }
    }
    return out->id != COLLIDER_NONE;
}

/* the free ids too: they decide which id the next one gets */
uint32_t colliders_hash(const Colliders *c) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &c->capacity, sizeof c->capacity);
    hash = fnv1a_bytes(hash, &c->id_end, sizeof c->id_end);
    hash = fnv1a_bytes(hash, &c->changes, sizeof c->changes);
    hash = fnv1a_bytes(hash, c->free_ids, (size_t)c->free_count * sizeof *c->free_ids);
    for (ColliderId id = 0; id < c->id_end; id++) {
        if (c->items[id].alive) {
            hash = collider_hash(hash, id, &c->items[id]);
        }
    }
    return hash;
}

/* every comparison is false for NaN */
static bool shape_is_sound(const Shape *s) {
    const float limit = COLLIDER_MAX_COORDINATE_M, most = COLLIDER_MAX_SIZE_M;
    bool placed = fabsf(s->at.x) <= limit && fabsf(s->at.y) <= limit && fabsf(s->z0) <= limit &&
                  fabsf(s->z1) <= limit;
    bool sized = s->half_m.x >= 0 && s->half_m.x <= most && s->half_m.y >= 0 &&
                 s->half_m.y <= most && s->radius_m >= 0 && s->radius_m <= most;
    bool has_width = s->radius_m > 0 || (s->half_m.x > 0 && s->half_m.y > 0);
    bool has_height = s->round_ends ? s->z1 >= s->z0 : s->z1 > s->z0;
    return placed && sized && has_width && has_height && s->z1 - s->z0 <= most;
}

static bool surface_is_sound(const SurfaceProps *surface) {
    return surface->restitution >= 0 && surface->restitution <= 1 && surface->friction >= 0 &&
           isfinite(surface->friction) && surface->rolling_resistance >= 0 &&
           isfinite(surface->rolling_resistance) && surface->cut_j_per_m2 >= 0 &&
           isfinite(surface->cut_j_per_m2);
}

static CellSpan cells_of(const Shape *s) {
    float reach_x = s->half_m.x + s->radius_m, reach_y = s->half_m.y + s->radius_m;
    return cell_span(s->at.x - reach_x, s->at.y - reach_y, s->at.x + reach_x, s->at.y + reach_y);
}

static uint32_t collider_hash(uint32_t hash, ColliderId id, const Collider *item) {
    const Shape *s = &item->shape;
    const float state[] = { s->at.x,
                            s->at.y,
                            s->half_m.x,
                            s->half_m.y,
                            s->radius_m,
                            s->z0,
                            s->z1,
                            s->round_ends ? 1.0f : 0.0f,
                            item->surface.friction,
                            item->surface.restitution,
                            item->surface.rolling_resistance,
                            item->surface.cut_j_per_m2 };
    hash = fnv1a_bytes(hash, &id, sizeof id);
    return fnv1a_bytes(hash, state, sizeof state);
}
