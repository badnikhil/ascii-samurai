/* ground_material: what bare ground is made of at a place. ground_material_at is the one rule, and
 * both views draw by it: the shape of the land says where rock, sand and the beds of brooks are,
 * and the map of the island (biomes.h) what lies there otherwise. */
#ifndef GROUND_MATERIAL_H
#define GROUND_MATERIAL_H
#include <stdbool.h>
#include <stdint.h>

#define GROUND_SHORE_M 1.2f     /* above the sea: up to here it is sand */
#define GROUND_ROCK_SLOPE 0.6f  /* 31 degrees: no soil stays on it */
#define GROUND_WET_SAND_M 0.22f /* above the sea: the waves reach it */
#define GROUND_BED_ROOT_M 14.0f /* of GroundPlace.stream_root_m: the bed of a stream */

typedef enum {
    GROUND_EARTH,
    GROUND_SAND,
    GROUND_WET_SAND,
    GROUND_ROCK,
    GROUND_PEBBLES,
    GROUND_LITTER,  /* of leaves, under trees */
    GROUND_SHEATHS, /* and dead leaves of bamboo: paler */
    GROUND_MUD,
    GROUND_TRODDEN, /* earth that is walked on every day */
    GROUND_MATERIALS
} GroundMaterial;

typedef struct {
    float above_sea_m; /* infinite where there is no sea */
    float slope;       /* rise over run, the steepest way */
    /* root of the area whose water runs through here, blended over the posts around: 0.25 to 0.56
     * of the one at the stream's own post, square metres */
    float stream_root_m;
    int32_t soil; /* the GroundMaterial of the map there; GROUND_EARTH without a map */
} GroundPlace;

/* PERF: inline and without a branch, so that a loop over a row of places is vectorised */
static inline GroundMaterial ground_material_at(GroundPlace place) {
    int32_t material = place.soil;
    const bool is_low = place.above_sea_m < GROUND_SHORE_M;
    material = is_low & (material == GROUND_EARTH) ? GROUND_SAND : material;
    const bool is_washed = place.above_sea_m < GROUND_WET_SAND_M;
    material = is_washed & (material == GROUND_SAND) ? GROUND_WET_SAND : material;
    material = place.slope > GROUND_ROCK_SLOPE ? GROUND_ROCK : material;
    material = place.stream_root_m > GROUND_BED_ROOT_M ? GROUND_PEBBLES : material;
    return (GroundMaterial)material;
}

#define GROUND_SOIL_M 1.6f          /* how deep the rock lies under level ground, on average */
#define GROUND_THIN_SOIL_SLOPE 0.3f /* from here on the soil gets thinner, until it is rock */

/* metres of soil or sand on the rock */
static inline float ground_soil_m(GroundPlace place) {
    const float left =
        (GROUND_ROCK_SLOPE - place.slope) / (GROUND_ROCK_SLOPE - GROUND_THIN_SOIL_SLOPE);
    return GROUND_SOIL_M * (left < 0 ? 0 : left > 1 ? 1 : left);
}
#endif
