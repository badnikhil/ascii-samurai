/* world: the bodies of the simulation in SI units, independent of any view.
 * Axes x east, y north, z up, metres; time in seconds; gravity on z. Entities
 * are points with a radius and a height that stand on the terrain, which
 * belongs to the sim root and is handed to each step. */
#ifndef WORLD_H
#define WORLD_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "colliders.h"
#include "rng.h"
#include "terrain.h"
#include "vec.h"

#define MAX_ENTITIES 64
#define JUMP_MPS 4.0f
#define ENTITY_WADE_DEPTH_M 1.1f /* of those in a World: chest deep for the hero */

typedef struct {
    Vec3 pos, prev, vel; /* prev = pos at the previous step, for render interpolation */
    float radius_m, height_m;
    float wade_depth_m; /* goes no deeper than this into the sea */
    /* Up and down things so high it steps in its gait, lifted and let down by climb_mps; 0: only
     * what is lower than 0.1 m, at once. */
    float step_m, climb_mps;
    float off_floor_m; /* on its way up a step below 0, down one above 0 ... */
    float lifts_mps;   /* ... and how fast it rises just now */
    float sunk_m; /* the bed under it is so much lower than the ground: in deep water */
    bool grounded;
} Entity;

typedef struct {
    Entity ents[MAX_ENTITIES];
    int32_t nents;
    Rng rng;
    uint32_t step;
} World;

void world_init(World *w, uint32_t seed); /* no entities, step 0 */
int32_t world_add_entity(World *w, Vec3 pos, float radius_m, float height_m); /* -1 when full */
/* the entities walk and fall; they go around the colliders and stand on what is flat on top */
void world_step(World *w, const Terrain *terrain, const Colliders *colliders, float dt_s);
uint32_t world_hash(const World *w); /* the live entities, the rng state, the step */

typedef struct { /* borrowed for a step */
    const Terrain *terrain;
    const Colliders *colliders;
} EntitySurroundings;

/* For whatever walks, also outside a World: an animal keeps an Entity of its own and steps it. One
 * step of walking and falling: around posts and walls, along water that is too deep, onto what is
 * low and flat on top, under what is over the head. Entities do not notice each other. The speed
 * over the ground is cut to radius_m per step, 13 m/s for the hero. */
void entity_step(Entity *e, const EntitySurroundings *around, float dt_s);
/* The highest top within radius_m of a point, no higher than `most_m`; -INFINITY without. One more
 * than a kerb above from_m is wide enough for a foot. Within rim_m around that it counts too, the
 * lower the farther: what is on its way there has to be so high by then. */
typedef struct {
    Vec2 at;
    float radius_m, rim_m;
    float from_m, most_m;
} TopQuery;
float top_under_m(const Colliders *colliders, const TopQuery *query);
/* Only the way round, for a walk of one's own: out of every collider beside it, straight away from
 * the surface, and the velocity with it, so that what is left of a step goes along a wall. Several
 * rounds, because the way out of one may lead into the next. Move by less than radius_m at a time,
 * or it may come out on the far side. */
void entity_go_around(Entity *e, const Colliders *colliders);
/* takes the speed that leads off the map from an entity at its edge */
void entity_stop_at_edge(Entity *e, const Terrain *terrain);
void entity_jump(Entity *e);             /* only when grounded */
void entity_place(Entity *e, Vec3 feet); /* there at once, at rest */

#endif
