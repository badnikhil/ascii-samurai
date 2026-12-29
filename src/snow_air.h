/* snow_air: snow that comes down from things: puffs, which break up in the air, and the lumps of a
 * slab that has slid off a roof, which fall whole and burst on the ground. Where a puff is follows
 * from where and when it set out; it is only for the picture and the sound. */
#ifndef SNOW_AIR_H
#define SNOW_AIR_H
#include <stdbool.h>
#include <stdint.h>

#include "snow.h"

#define SNOW_PUFFS 128 /* these two: powers of two; one more takes the place of the oldest */
#define SNOW_LUMPS 256
#define SNOW_THUDS 8

typedef struct {
    Vec3 at, mps;
    float ground_m; /* the height of the snow under it */
    float share;    /* 0..1 of what the crown of a bamboo holds */
    float wide_m;
    bool bursts; /* flies out all round, from something that struck the ground */
    uint32_t step; /* of SnowAir */
} SnowPuff;

typedef struct {
    Vec3 at, mps; /* as it broke off the slab */
    Vec3 half_m;  /* along the eaves, down the slope, thick */
    float ground_m, lands_s;
    uint32_t step, seed;
    bool is_down;
} SnowLump;

typedef struct { /* for the ear, and for what stands on the ground near by */
    Vec3 at;
    float kg;
    bool is_slab; /* else the load of a bough */
} SnowThud;

typedef struct {
    uint32_t step;
    SnowPuff puffs[SNOW_PUFFS];
    SnowLump lumps[SNOW_LUMPS];
    SnowThud thuds[SNOW_THUDS];
    uint32_t puffed, broke, thudded; /* so many so far, as Snow.trodden */
} SnowAir;

void snow_air_puff(SnowAir *air, SnowPuff puff); /* its step is set here */
void snow_air_lump(SnowAir *air, SnowLump lump); /* its step and lands_s too */
void snow_air_thud(SnowAir *air, SnowThud thud);
/* lumps that land grow into heaps */
void snow_air_step(SnowAir *air, Snow *snow);

static inline uint32_t snow_air_kept(uint32_t made, uint32_t room) {
    return made < room ? made : room;
}
#endif
