/* sim_splash: whatever falls into water, or lands in a puddle, throws it up, by its weight and its
 * speed. The marks of hero_swim.h carry it to the picture, the rings and the sound. */
#ifndef SIM_SPLASH_H
#define SIM_SPLASH_H
#include "sim.h"

#define SPLASH_HARDEST 2.5f /* of SwimMark.hard; 1 is her foot at a run */

typedef struct {
    Vec3 at;     /* the middle of it, in the world */
    Vec2 half_m; /* half of the line on which it meets the water; 0: a point */
    float kg, mps;
} Splash;

/* false: there is no water */
bool sim_splash(Sim *sim, const Splash *splash);
/* a flame went out there */
void sim_splash_hiss(Sim *sim, Vec3 at);
/* the stones that hit the ground in this step */
void sim_splash_stones(Sim *sim);
#endif
