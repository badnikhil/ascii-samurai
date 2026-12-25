/* biomes_fixture: what the tests of biomes share: test_biomes.c, test_biomes_water.c. */
#ifndef BIOMES_FIXTURE_H
#define BIOMES_FIXTURE_H
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "biomes.h"
#include "terrain_island.h"
#include "vec.h"

#define SEED 7u
#define POSTS (ISLAND_POSTS * ISLAND_POSTS)

static const Vec2 HOME_M = { ISLAND_HOME_X_M, ISLAND_HOME_Y_M };

typedef struct {
    Terrain terrain;
    Biomes biomes;
    float *natural_m; /* the heights that terrain_generate made */
} Island;

static inline bool island_make(Island *island, uint32_t seed);
static inline const Island *default_island(void);
static inline Vec2 point_of(int32_t post);

static inline bool island_make(Island *island, uint32_t seed) {
    *island = (Island){ .natural_m = malloc(POSTS * sizeof *island->natural_m) };
    if (!island->natural_m || !terrain_generate(&island->terrain, seed)) {
        return false;
    }
    memcpy(island->natural_m, island->terrain.height, POSTS * sizeof *island->natural_m);
    return biomes_make(&island->biomes, &island->terrain, &(PlacesConfig){ seed, HOME_M });
}

/* made once for all tests of this file */
static inline const Island *default_island(void) {
    static Island made;
    if (!made.biomes.biome && !island_make(&made, SEED)) {
        abort();
    }
    return &made;
}

static inline Vec2 point_of(int32_t post) {
    return (Vec2){ (float)(post % ISLAND_POSTS), (float)(post / ISLAND_POSTS) };
}
#endif
