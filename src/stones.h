/* stones: rigid bodies the player can throw, so the physics of bodies.h can be
 * seen in the game. Each stone is a body plus an entity of the world that
 * copies its place, which is what the views draw. The newest stone replaces
 * the oldest once STONES_MAX lie around. */
#ifndef STONES_H
#define STONES_H
#include <stdbool.h>
#include <stdint.h>

#include "bodies.h"
#include "grid.h"
#include "world.h"

#define STONES_MAX 32

typedef struct {
    Bodies bodies;
    int32_t entity_of[STONES_MAX]; /* the world entity that shows each body, by BodyId */
    int32_t thrown;                /* since the start */
} Stones;

MUST_CHECK bool stones_init(Stones *s);
void stones_shutdown(Stones *s);
void stones_throw(Stones *s, World *w, Vec3 from, Vec3 vel_mps);
void stones_step(Stones *s, World *w, float dt_s); /* after world_step: it places the entities */
#endif
