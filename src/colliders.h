/* colliders: the solid things that do not move: trunks and stems, rocks, posts, walls. Whoever
 * owns the thing adds its shape here once and removes it by its id; bodies bounce off it and the
 * hero walks around it. All shapes stand upright, walls run east-west or north-south.
 *
 * Nothing here is stepped: adding and removing keeps the search grid current, so every question
 * sees the change at once. Bodies that sleep wake in the next step after any change, so nothing
 * hangs in the air where something was taken away, or sleeps inside something new. */
#ifndef COLLIDERS_H
#define COLLIDERS_H
#include <stdbool.h>
#include <stdint.h>

#include "cell_grid.h"
#include "must_check.h"
#include "shape.h"
#include "surface.h"
#include "vec.h"

#define COLLIDERS_DEFAULT_CAPACITY 32768
#define COLLIDER_NONE (-1)
#define COLLIDER_MAX_COORDINATE_M 1e6f
#define COLLIDER_MAX_SIZE_M 1000.0f

typedef int32_t ColliderId; /* stable until it is removed, then reused */

typedef struct {
    Shape shape;
    SurfaceProps surface; /* what a body feels: a contact uses the lesser of the two */
    bool alive;
    bool is_prop; /* drawn as a plain box, because no system draws it: for scenes and tests */
} Collider;

typedef struct {
    Collider *items;
    ColliderId *free_ids; /* released ids, free_count of them, reused last-in first-out */
    CellGrid grid;
    int32_t capacity, count, free_count;
    int32_t id_end;       /* one past the highest id ever used: the range to scan for `alive` */
    int32_t dropped_adds; /* refused because there was no room */
    uint32_t changes;     /* adds and removals so far: how the bodies notice one */
    const struct RopeBridge *deck; /* borrowed: a floor that moves and is no shape; NULL: none */
} Colliders;

typedef struct { /* where a moving ball or upright capsule first touches something */
    ColliderId id;
    float share; /* of the path, 0..1 */
    Vec3 normal;
} ColliderHit;

MUST_CHECK bool colliders_init(Colliders *c, int32_t capacity); /* all memory is taken here */
void colliders_shutdown(Colliders *c); /* safe on a zeroed or already shut down Colliders */

/* The shape comes from shape_post, shape_wall or shape_ball; let it reach below the ground on a
 * slope. COLLIDER_NONE when there is no room (counted in dropped_adds) or a number is not finite,
 * no size, or past the limits above. */
ColliderId colliders_add(Colliders *c, const Shape *shape, const SurfaceProps *surface);
/* the same, and drawn as a plain wooden box */
ColliderId colliders_add_prop(Colliders *c, const Shape *shape, const SurfaceProps *surface);
void colliders_remove(Colliders *c, ColliderId id);

/* The ids whose footprint comes within radius_m of `at`, at any height, lowest first; at most
 * `max` of them. Returns how many it wrote. */
int32_t colliders_query_circle(const Colliders *c, Vec2 at, float radius_m, ColliderId *out,
                               int32_t max);
/* The first thing in the way of a ball of path->radius_m, or of an upright capsule whose lower
 * end follows the path and which is shaft_m longer; radius 0 is a line of sight. A collider in
 * which the path starts does not count: nothing keeps a body from leaving it. False when the way is
 * clear. ponytail: looks at every cell of the path's rectangle; a sight line of 100 m across the
 * diagonal is 1300 cells. Walk only the cells along the line when many long ones are asked. */
bool colliders_sweep(const Colliders *c, const ShapePath *path, float shaft_m, ColliderHit *out);
uint32_t colliders_hash(const Colliders *c);

static inline const Collider *colliders_get(const Colliders *c, ColliderId id) {
    return &c->items[id];
}
#endif
