/* river_pool: the one reach of a river where she can swim. The heights of the island are frozen and
 * nothing here changes them: this is how much deeper the water is for her than the ground says, a
 * hollow some 34 m long in the middle of the river, inside its water. Whatever else reads the
 * ground finds it as ever; the water hides the bed there. */
#ifndef RIVER_POOL_H
#define RIVER_POOL_H
#include "biomes.h"
#include "terrain.h"
#include "waterfall.h"

typedef struct {
    Vec2 at_m;
    float deep_m; /* so much deeper in its middle; 0: the island has none */
    float half_m; /* from its middle to where the river is as it was */
    float full_m; /* water so deep by the ground is all pool, a fifth as deep none */
} RiverPool;

/* A broad, gentle reach away from places, paths and the waterfall. */
RiverPool river_pool_find(MappedLand land, const Waterfall *fall);
/* How much lower than the ground its bed is at a point; 0 outside, on the banks and in the
 * shallows beside them. */
float river_pool_deeper_m(const RiverPool *pool, const Terrain *t, Vec2 at_m);
#endif
