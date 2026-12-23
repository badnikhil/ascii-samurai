/* grass_sow: what grows where. A wild meadow for the whole ground, the same for the same seed. */
#ifndef GRASS_SOW_H
#define GRASS_SOW_H
#include "grass.h"
#include "terrain.h"

/* Covers the ground with full-grown grass: tall and short stretches, clumps and bare patches,
 * thick on plains and gentle slopes, taller where water gathers, shorter and thinner towards the
 * heights; none in the sea, on beaches, on rock-steep slopes and in the beds of streams. Call it
 * once the terrain has its shape. */
void grass_sow(Grass *grass, const Terrain *terrain);
/* bare ground in every cell that the box from min to max (metres) touches */
void grass_clear(Grass *grass, Vec2 min, Vec2 max);
#endif
