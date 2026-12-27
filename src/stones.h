/* stones: the bodies the hero throws or a scene lays down, and how they look in both views. They
 * live in the pool of all bodies; here is which ones they are. The newest stone replaces the
 * oldest once STONES_MAX lie around. */
#ifndef STONES_H
#define STONES_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "colliders.h"
#include "view.h"
#include "world.h"

#define STONES_MAX 32
#define STONE_RADIUS_M 0.05f

typedef struct {
    BodyId ids[STONES_MAX]; /* stone n since the start is ids[n % STONES_MAX] */
    int32_t thrown;         /* since the start */
} Stones;

typedef struct {
    const Entity *thrower;
    Vec2 aim;
    float charge_s;
} StoneThrow;

/* a granite stone of STONE_RADIUS_M with its centre at `from`; false when there is no room or the
 * speed is not one a body can have */
bool stones_add(Stones *s, Bodies *bodies, Vec3 from, Vec3 vel_mps);
/* From the thrower's hand at 45 degrees upwards along `aim` (unit), at a speed that grows with
 * the time the throw was charged, plus the thrower's own velocity. The hand is just outside the
 * thrower's body, or nearer when a collider is in the way. */
void stones_throw(Stones *s, const StoneThrow *how, Bodies *bodies, const Colliders *colliders);
/* the same for a stone of another size */
bool stones_add_as(Stones *s, Bodies *bodies, const BodySpawn *size, Vec3 vel_mps);
uint32_t stones_hash(const Stones *s); /* which bodies they are, not the bodies */

void stones_draw_topdown(const Stones *s, const Bodies *bodies, const ViewFrame *frame,
                         ViewOut *out);
void stones_draw_side(const Stones *s, const Bodies *bodies, const ViewFrame *frame, ViewOut *out);
#endif
