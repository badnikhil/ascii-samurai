/* look_bell: what moves of the temple bell in the picture, of the same faces as the village: the
 * bell, its beam and ropes, its two lanterns; its ring as signs in air that holds something, and on
 * the water. */
#ifndef LOOK_BELL_H
#define LOOK_BELL_H
#include "look_rings.h"
#include "village_look.h"

struct LookScene;
struct Sim;

/* after look_wood_collect */
void look_bell_collect(VillageLook *look, const struct Sim *sim, float alpha);
void look_bell_rings(LookRings *rings, const struct Sim *sim); /* in a new step of the simulation */
void look_bell_ring(struct LookScene *look, const struct Sim *sim);
/* signs on its outside when each has its usual size */
int32_t look_bell_signs(void);
#endif
