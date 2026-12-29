/* thrown_water: the water out of a pail, in lumps that fly as anything thrown does, until they come
 * down on a roof, where they wet the straw, or on the ground. */
#ifndef THROWN_WATER_H
#define THROWN_WATER_H
#include "roof_fire.h"

#define WATER_LUMPS_OF_PAIL 22
#define WATER_LUMPS_MAX (8 * WATER_LUMPS_OF_PAIL)
#define WATER_STEAMS_S 2.4f

typedef struct {
    Vec3 at, vel_mps;
    float kg;       /* 0: it does not fly */
    float landed_s; /* since it came down on a roof; 0: it did not, or long ago */
    float steams;   /* 0..1: how hot it was there */
} WaterLump;

typedef struct ThrownWater {
    WaterLump all[WATER_LUMPS_MAX];
    uint32_t thrown; /* lumps, so far */
    float on_roofs_kg; /* since the start */
    Vec3 hissed_at;    /* one of this step came down on flames */
    bool hisses;
} ThrownWater;

/* the least speed that gets there from here, m/s, and the way to throw it for that */
float throw_least_mps(Vec3 from, Vec3 to, Vec3 *out_way);
/* one lump more */
void thrown_water_leave(ThrownWater *water, Vec3 from, Vec3 vel_mps, float kg);
void thrown_water_step(ThrownWater *water, RoofFires *fires, const RoofFireAround *around,
                       const Terrain *terrain, float dt_s);
uint32_t thrown_water_hash(uint32_t hash, const ThrownWater *water); /* `hash` if none ever flew */
#endif
