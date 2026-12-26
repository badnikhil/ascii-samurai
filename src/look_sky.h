/* look_sky: what the 3D picture needs to know of the sky besides the light: how bright it is shown,
 * where the moon stands, how the stars are turned, which of them can be seen, and the shooting
 * star. All of it is the simulation's; sky.glsl draws it. */
#ifndef LOOK_SKY_H
#define LOOK_SKY_H
#include "look_clouds.h"
#include "stars.h"

struct Sim;

typedef struct {
    LookClouds clouds; /* their shadows where the sun stands overhead */
    Vec3 to_moon;
    float by_sun, by_moon; /* how bright the middle of a clear sky is in the picture */
    float moon_seen;       /* 0..1: a thin young moon is lost in the light of the day */
    const Stars *stars;
    SkyTurn turn;
    float faintest; /* the magnitude of the faintest star to be seen overhead */
    Meteor meteor;
} LookSky;

/* back_s: so long before the end of the step is the moment of the picture */
LookSky look_sky_at(const struct Sim *sim, float back_s);
/* the middle of a clear sky in the picture; sun_z: the sine of the sun's height */
float look_sky_level(float sun_z);
#endif
