/* biome: the kinds of country there are, and how much of what grows or lies in each. The numbers
 * are kept in the map of the island (biomes.h), so a new kind goes to the end. */
#ifndef BIOME_H
#define BIOME_H

typedef enum {
    BIOME_MEADOW, /* 0: also what ground without a map is */
    BIOME_SEA,
    BIOME_BEACH,
    BIOME_ROCK,
    BIOME_RIVER, /* the bed of a stream that always has water */
    BIOME_POND,  /* the bed of a pond */
    BIOME_WETLAND,
    BIOME_FOREST,
    BIOME_BAMBOO,
    BIOME_PATH,
    BIOME_VILLAGE,
    BIOME_BROOK, /* a bed that has water now and then: a metre of pebbles in the meadow */
    BIOME_COUNT
} Biome;

/* What stands in a kind of country on average. The systems that plant and place things take their
 * numbers from here and thin them out by themselves where the ground is steep or worn. */
typedef struct {
    float grass_growth;   /* 0 none .. 1 as on a meadow */
    float grass_taller;   /* above 0: more of it tall, below: short; added to a noise of 0..1 */
    float trees_per_m2;   /* trunks of grown trees */
    float bamboo_per_m2;  /* culms */
    float rocks_per_m2;   /* stones larger than 10 cm */
    float flowers_per_m2; /* flowering stems in their season */
} BiomeDensity;

extern const BiomeDensity BIOME_DENSITY[BIOME_COUNT];
extern const char *const BIOME_NAMES[BIOME_COUNT]; /* for the legend of the map */
#endif
