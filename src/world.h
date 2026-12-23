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

typedef struct {
    Vec3 pos, prev, vel; /* prev = pos at the previous step, for render interpolation */
    float radius_m, height_m;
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
void entity_set_walk(Entity *e, Vec2 direction, float speed_mps); /* direction is normalised */
/* takes the speed that leads off the map from an entity at its edge */
void entity_stop_at_edge(Entity *e, const Terrain *terrain);
void entity_jump(Entity *e);             /* only when grounded */
void entity_place(Entity *e, Vec3 feet); /* there at once, at rest */

#endif
