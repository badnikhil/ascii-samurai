/* stones: rigid bodies the hero throws. Each stone is a body plus an entity of
 * the world that copies its place, which is what the views draw. The newest
 * stone replaces the oldest once STONES_MAX lie around. */
#ifndef STONES_H
#define STONES_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "must_check.h"
#include "world.h"

#define STONES_MAX 32

typedef struct {
    Bodies bodies;
    int32_t entity_of[STONES_MAX]; /* the world entity that shows each body, by BodyId */
    int32_t thrown;                /* since the start */
} Stones;

MUST_CHECK bool stones_init(Stones *s);
void stones_shutdown(Stones *s); /* safe on a zeroed or already shut down Stones */
/* From the thrower's hand at 45 degrees upwards along `aim` (unit), at a speed that grows with
 * the time the throw was charged, plus the thrower's own velocity. */
void stones_throw(Stones *s, World *w, const Entity *thrower, Vec2 aim, float charge_s);
void stones_step(Stones *s, World *w, float dt_s); /* after world_step: it places the entities */
uint32_t stones_hash(const Stones *s);
#endif
