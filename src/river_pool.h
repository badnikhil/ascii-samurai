/* river_pool: the one place where a river of the island is deep enough to swim: a reach of some 34
 * m that the water has scoured out, 1.9 m deep in the middle and as broad again as the river. Its
 * surface is that of the river before; only the bed is lower and the banks stand farther apart. */
#ifndef RIVER_POOL_H
#define RIVER_POOL_H
#include "biomes.h"
#include "terrain.h"
#include "waterfall.h"

#define RIVER_POOL_HALF_M 17.0f /* from its middle to where the river is as it was */

/* so much deeper than elsewhere the river is there, metres */
static inline float river_pool_deeper_m(const Terrain *t, Vec2 at_m) {
    const Vec2 off = vec2_scale(vec2_sub(at_m, t->pool.at_m), 1 / RIVER_POOL_HALF_M);
    return t->pool.deep_m * fmaxf(1 - vec2_dot(off, off), 0);
}
/* Finds a broad, gentle reach away from places, paths and the waterfall and digs. An island
 * without one keeps its rivers as they are (pool.deep_m 0). */
void river_pool_make(Terrain *t, Biomes *biomes, const Waterfall *fall);
#endif
