/* look_taper: the small flame at the end of the pole with which somebody lights the lanterns, as a
 * lamp and as a thing of the 3D picture. */
#ifndef LOOK_TAPER_H
#define LOOK_TAPER_H
#include "look_scene.h"
#include "villagers.h"

/* after the lamps of the village are in the set, and before look_lamps_collect */
void look_tapers_collect(LookScene *look, const Villagers *folk, float alpha);
#endif
