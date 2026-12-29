/* puddles: the water that lies on the ground. One number per cell of the ground grid: the first
 * PUDDLES_SKIN_MM of it wet the ground, what is more stands on it, runs to where the ground is
 * lower, soaks in by the kind of soil and dries. Hollows of a few centimetres, too small for the
 * terrain, are laid over it by noise, so that level ground has puddles where real ground has.
 *
 * The water goes by the calendar, as the weather and the soil do: an hour of rain is a minute;
 * while a take holds the calendar it goes on at that pace. In a calendar minute water runs farther
 * than anyone sees, so the flow has no speed here: each pass evens out the levels of neighbours,
 * and what stands higher than the brim of its hollow has run away. */
#ifndef PUDDLES_H
#define PUDDLES_H
#include <stdbool.h>
#include <stdint.h>

#include "atmosphere.h"
#include "biomes.h"
#include "clock.h"
#include "colliders.h"
#include "grass.h"
#include "ground.h"
#include "hero_gait.h"
#include "must_check.h"
#include "rain.h"
#include "sky_light.h"
#include "terrain.h"

#define PUDDLES_UNITS_PER_MM 100.0f
/* what bare ground holds in its uppermost grains before water stands on it; estimated */
#define PUDDLES_SKIN_MM 0.6f
#define PUDDLES_SKIN 60      /* the same in units */
#define PUDDLES_DEEP_MM 4.0f /* from here on it is a puddle; PUDDLE_MM in common.glsl */

enum {
    PUDDLES_CELLS = GROUND_ACTIVE_COLS * GROUND_ACTIVE_ROWS,
    PUDDLES_TILES = GROUND_ACTIVE_TILES_X * GROUND_ACTIVE_TILES_Y
};

typedef enum {
    SOIL_TURF,
    SOIL_EARTH,
    SOIL_TRODDEN, /* paths and yards */
    SOIL_SILT,    /* the bottom of puddles, and bog */
    SOIL_LITTER,  /* under trees */
    SOIL_SAND,
    SOIL_ROCK,
    SOIL_WATER, /* sea, pond, beds of streams: what runs in is gone */
    SOIL_COUNT
} Soil;

typedef struct { /* so much since the start, in units */
    double rain, drying, soaked[SOIL_COUNT];
} PuddlesSum;

typedef struct {
    const GroundGrid *grid; /* borrowed for as long as the puddles live */
    uint32_t seed;
    uint16_t *water;  /* owned: units on each cell of the grid */
    double *tile_day; /* owned: the calendar day that each tile of the grid stands at */
    bool has_begun;
    PuddlesSum sum, row_sum[GROUND_ACTIVE_TILES_Y]; /* now, and when a row had its last turn */

    /* What the ground is like round her. World tile (tx, ty) is at tx % TILES_X, ty % TILES_Y; it
     * follows from the land, the grass, the colliders and the covers of the rain. */
    uint32_t tile_key[PUDDLES_TILES];
    int32_t bed[PUDDLES_CELLS];        /* the ground with its hollows, in units */
    uint16_t holds[PUDDLES_CELLS];     /* units of water, up to the brim of its hollow */
    uint8_t soil[PUDDLES_CELLS];       /* Soil */
    uint8_t rain_share[PUDDLES_CELLS]; /* 0 under a roof, 1 in the open, more under its eaves */

    bool foot_was_down[SIDE_COUNT];
} Puddles;

typedef struct {
    const Atmosphere *air;
    const SkyLight *sky;
    const Terrain *terrain;
    const Colliders *colliders;
    const Grass *grass;
    const Rain *rain;
    const SimClock *clock;
    const Biomes *biomes; /* a zeroed one where there is no map */
} PuddlesAround;

MUST_CHECK bool puddles_init(Puddles *puddles, const GroundGrid *grid, uint32_t seed);
void puddles_shutdown(Puddles *puddles);
/* One row of tiles of the active rect in each step, so all of them 5 times a second. */
void puddles_step(Puddles *puddles, const PuddlesAround *around);
/* her steps splash where water stands */
void puddles_tread(Puddles *puddles, const HeroGait *gait, Rain *rain);
uint32_t puddles_hash(const Puddles *puddles);

/* round her, for spill.c: the ground there with its hollows, metres over 0 (what stands on it is
 * some metres of wall), and the water that its hollow holds up to the brim */
double puddles_bed_m(const Puddles *puddles, GroundCell cell);
float puddles_holds_mm(const Puddles *puddles, GroundCell cell);

/* For whoever asks how wet a place is: 0 dry .. 1 as dark as wet ground gets. A place far from her
 * is as it was when she left it. */
static inline float puddles_wetness_at(const Puddles *p, Vec2 at_m) {
    const float part = (float)p->water[ground_index_at(p->grid, at_m)] / PUDDLES_SKIN;
    return part < 1 ? part : 1;
}

/* the water that stands on the cell there, 0 on ground that is only wet */
static inline float puddles_depth_mm(const Puddles *p, Vec2 at_m) {
    const int32_t water = p->water[ground_index_at(p->grid, at_m)];
    return water > PUDDLES_SKIN ? (float)(water - PUDDLES_SKIN) / PUDDLES_UNITS_PER_MM : 0;
}
#endif
