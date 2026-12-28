/* look_swim: what the water does round a swimmer, for the 3D picture: the rings of her strokes and
 * her wake, drops that fly up where she strikes it, and the water that runs off her when she has
 * come out. All of it follows from hero_swim.h; nothing is stored. */
#ifndef LOOK_SWIM_H
#define LOOK_SWIM_H
#include "look_scene.h"
#include "river_pool.h"

struct Sim;

/* once for a land: no stone stands where she swims */
void look_swim_clear_pool(LookLand *land, const RiverPool *pool, const Terrain *t);
/* in a picture with a new step of the simulation, while she floats */
void look_swim_rings(LookRings *rings, const struct Sim *sim);
/* the same of whatever fell in */
void look_swim_rings_of_things(LookRings *rings, const struct Sim *sim);
/* the drops, after look_blow_collect: they are letters of the same kind */
void look_swim_drops(LookScene *look, const struct Sim *sim);
/* one drop, a letter that is long along its way */
void look_swim_add_drop(LookScene *look, Vec3 pos, Vec3 vel, float size_m, uint32_t pick);
/* The ground of the simulation goes on under the pond of a garden: the picture lets her down to its
 * bed, by so much; not while she is on a bridge over it. */
float look_swim_in_pond_m(const struct Sim *sim, Vec3 her);
#endif
