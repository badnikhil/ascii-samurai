/* terrain_island: the island the game is played on, made from the seed at start-up. A plan on a
 * coarse grid says where the coast runs and how strongly the land rises: a ridge from west to
 * east, a plain with a bay in the south. Rivers then cut the valleys, and the result is drawn out
 * to posts 1 m apart, with beaches, steep shores, a sea bed and small relief. */
#ifndef TERRAIN_ISLAND_H
#define TERRAIN_ISLAND_H
#include <stdint.h>

#include "must_check.h"
#include "terrain.h"

#define ISLAND_POSTS 1024 /* per axis: the island and the sea around it */
/* the middle of the plain by the bay, on every island: level dry ground for a village, and where
 * the game starts */
#define ISLAND_HOME_X_M 512.0f
#define ISLAND_HOME_Y_M 290.0f

/* Allocates the terrain and shapes it. False (with a message) when the memory is not there, and
 * then nothing is held. The same seed gives the same bits. */
MUST_CHECK bool terrain_generate(Terrain *t, uint32_t seed);
#endif
