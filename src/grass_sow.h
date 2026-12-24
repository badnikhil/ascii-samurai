/* grass_sow: what grows where. A wild meadow for the whole ground, the same for the same seed. */
#ifndef GRASS_SOW_H
#define GRASS_SOW_H
#include "biomes.h"
#include "grass.h"

/* Covers the ground with full-grown grass: tall and short stretches, clumps and bare patches,
 * thick on plains and gentle slopes, taller where water gathers, shorter and thinner towards the
 * heights; none in the sea, on beaches, on rock-steep slopes, in the beds of streams and on paths,
 * little under trees and bamboo. Call it once the terrain has its shape and the map is made. */
void grass_sow(Grass *grass, MappedLand land);
/* bare ground in every cell that the box from min to max (metres) touches */
void grass_clear(Grass *grass, Vec2 min, Vec2 max);
#endif
