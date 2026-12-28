/* fire_brands: burning straw that a house on fire throws up. The hot air over the flames lifts it,
 * the wind carries it off, and it falls again at its own speed. Where it comes down on dry thatch
 * and burns on for long enough, that catches; on dry grass it may light the grass. So the wind says
 * where a fire goes next, and in a calm most brands fall back on the house they came from. */
#ifndef FIRE_BRANDS_H
#define FIRE_BRANDS_H
#include "roof_fire.h"

#define BRANDS_MAX 160

typedef struct {
    Vec3 at, vel_mps;
    float left_s;     /* until it is out; 0: there is none */
    float falls_mps;  /* in still air, in the end */
    int32_t from;     /* the house, of Village.houses */
    bool lies;        /* on a roof */
} FireBrand;

typedef struct {
    FireBrand all[BRANDS_MAX];
    uint32_t thrown, landed; /* so many so far; the second: on another house, still burning */
    Vec2 fell_at; /* on the ground, in this step, still burning */
    bool fell;
} FireBrands;

void fire_brands_step(FireBrands *brands, RoofFires *fires, const RoofFireAround *around,
                      const Terrain *terrain, float dt_s);
uint32_t fire_brands_hash(uint32_t hash, const FireBrands *brands); /* `hash` if none ever flew */
#endif
