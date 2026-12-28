/* look_scraps: black scraps of cloth that burns. They are torn off at its edge, go up with the hot
 * air, are carried off by the wind, come down and lie for a moment. Only for the picture. */
#ifndef LOOK_SCRAPS_H
#define LOOK_SCRAPS_H
#include "terrain.h"
#include "wind.h"

#define SCRAPS_MAX 96

typedef struct {
    Vec3 at_m, mps; /* in the world */
    float age_s;
    float left_s; /* 0: this place is free */
    uint32_t own; /* a number of its own */
} Scrap;

typedef struct { /* zeroed: none */
    Scrap all[SCRAPS_MAX];
    uint32_t thrown;
} Scraps;

void scraps_throw(Scraps *scraps, Vec3 at_m);
void scraps_step(Scraps *scraps, const WindField *wind, const Terrain *terrain, float dt_s);
#endif
