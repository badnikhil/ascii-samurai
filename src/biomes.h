/* biomes: the map of the island: for every square metre what kind of country it is, how moist, and
 * where the named places are. It is worked out once from the land and the seed and never changes,
 * so a save needs no more than the seed. Everything that plants, builds or walks reads it here.
 *
 * How it goes with the other rules: what bare ground looks like stays the business of
 * ground_material_at, which knows the height, the slope and the brook at a place to the decimetre;
 * the map tells it what lies there otherwise (biome_ground). Rock, beach and brook on the map are
 * found with that same rule, so the two cannot disagree. How well grass grows stays with grass_sow,
 * which takes the share of the biome from here. */
#ifndef BIOMES_H
#define BIOMES_H
#include <stdbool.h>
#include <stdint.h>

#include "biome.h"
#include "biome_places.h"
#include "ground_material.h"
#include "must_check.h"
#include "terrain.h"

typedef struct {
    int32_t first, count; /* of Biomes.path_points */
} PathSpan;

typedef struct {
    int32_t posts_x, posts_y; /* 0 on ground without a map: all of it is meadow */
    uint8_t *biome;           /* a Biome for each post of the terrain, in the same order */
    uint8_t *moisture;        /* see moisture_map; / MOISTURE_STEPS */
    NamedPlace places[PLACE_COUNT];
    /* The middle of every path, points up to 3 m apart: paths[p] leads from place p back to the
     * village, that of the north shore to the pass, and that of the village from home to it. Those
     * that run together are there each for itself. A path crosses water where biomes_at says river
     * or brook: the map itself shows no path there, nor on beaches and in the pond. */
    Vec2 *path_points;
    PathSpan paths[PLACE_COUNT];
    float pond_level_m; /* the surface of the pond when it is full */
    uint32_t hash;      /* of all of the above, as biomes_make left it */
} Biomes;

typedef struct { /* the ground and what is on it, for those who draw or plant it; borrowed */
    const Terrain *terrain;
    const Biomes *biomes; /* a zeroed one where there is no map */
} MappedLand;

/* Chooses the places on the land as it is, digs the pond and the beds of the rivers into it (see
 * water_beds.h), then says what everything is: so call it once, on new land. False (with a message)
 * when the memory is not there; then nothing is held, but the land may be dug already: give it up
 * too. */
MUST_CHECK bool biomes_make(Biomes *biomes, Terrain *t, const PlacesConfig *config);
void biomes_free(Biomes *biomes); /* safe on a zeroed one */
uint32_t biomes_hash(const Biomes *biomes);

/* what lies on the ground there, for ground_material_at */
extern const uint8_t BIOME_GROUND[BIOME_COUNT]; /* a GroundMaterial each */

/* The height at which the water stands when nothing moves it: of the full pond, of the rivers at
 * their usual depth, else of the sea. No water is there yet.
 * It goes on for some metres into the banks, where the ground is higher. So whoever draws or fills
 * water asks at every point, whatever kind of country it is, and lets the ground cut it: depth =
 * this - the height of the ground, where that is above 0. Going by the kind instead gives a shore
 * of steps a metre long. Between two posts of a river the level may jump: where it falls steeply,
 * and by up to some 0.6 m where it meets the sea.
 * PERF: some 0.2 us a point beside a river and away from it: once for each cell at the start,
 * never in a frame. */
float biomes_water_level_m(const Biomes *biomes, const Terrain *t, Vec2 at_m);

/* Where she appears: at home, and where that lies in water, on the first point of the path from
 * there to the village that does not. */
Vec2 biomes_start(const Biomes *biomes, const Terrain *t, Vec2 home_m);

/* the post nearest to a point, which may lie outside the map */
static inline int32_t biomes_post(const Biomes *biomes, float x, float y) {
    const int32_t col = (int32_t)(terrain_clamp(x, (float)(biomes->posts_x - 1)) + 0.5f);
    const int32_t row = (int32_t)(terrain_clamp(y, (float)(biomes->posts_y - 1)) + 0.5f);
    return col + row * biomes->posts_x;
}

static inline Biome biomes_at(const Biomes *biomes, float x, float y) {
    return biomes->biome ? (Biome)biomes->biome[biomes_post(biomes, x, y)] : BIOME_MEADOW;
}
#define BORDER_M 3.0f        /* so wide is the band in which two kinds of country mix */
#define NARROW_BORDER_M 1.0f /* beside what is itself only a few metres wide */

/* The kind of country of a spot smaller than a post, chosen by its own random `bits` from those
 * within half a border: so every border is a band of spots of either kind, not a line. Right for
 * grass and leaves; a trunk or a stone also asks biomes_at, or it may stand on a path or in a
 * river. */
static inline Biome biomes_spot(const Biomes *biomes, Vec2 at_m, uint32_t bits) {
    if (!biomes->biome) {
        return BIOME_MEADOW;
    }
    const float per_step = 1.0f / (UINT16_MAX + 1); /* 16 bits for each axis */
    const float aside_x = (float)(int32_t)(bits & UINT16_MAX) * per_step - 0.5f;
    const float aside_y = (float)(int32_t)(bits >> 16) * per_step - 0.5f;
    const Biome here = biomes_at(biomes, at_m.x, at_m.y);
    const Biome there = biomes_at(biomes, at_m.x + aside_x * BORDER_M, at_m.y + aside_y * BORDER_M);
    const bool is_narrow =
        here == BIOME_PATH || there == BIOME_PATH || here == BIOME_RIVER || there == BIOME_RIVER;
    return is_narrow ? biomes_at(biomes, at_m.x + aside_x * NARROW_BORDER_M,
                                 at_m.y + aside_y * NARROW_BORDER_M)
                     : there;
}
#endif
