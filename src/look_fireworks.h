/* look_fireworks: the fireworks in the 3D picture. Every burst is a light: by night the land, the
 * houses and the people are lit in its colour from where its stars are, with shadows that turn as
 * they fall. Its stars, trails and smoke are letters made on the card (glr_fireworks.h). */
#ifndef LOOK_FIREWORKS_H
#define LOOK_FIREWORKS_H
#include <stdint.h>

#include "vec.h"

struct LookScene;
struct Sim;

/* In look_scene_collect, after the lightning. about: what the picture is of, metres in the world */
void look_fireworks_light(struct LookScene *look, const struct Sim *sim, Vec3 about);
/* the lit fuse and the fire out of a tube, each as a lamp of the set, numbered from `lamps` on:
 * returns how many the set has then */
int32_t look_fireworks_lamps(struct LookScene *look, const struct Sim *sim, int32_t lamps);
/* the battery, the lit fuse and the fire out of a tube; after look_fires_collect */
void look_fireworks_collect(struct LookScene *look, const struct Sim *sim);
#endif
