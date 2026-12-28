/* look_roof_fire: houses on fire as the 3D picture draws them: their faces in small parts, each as
 * far gone as the cells of roof_fire.h under it, and the frame that comes to light as the straw
 * thins. Flames and light are in look_flames.h. */
#ifndef LOOK_ROOF_FIRE_H
#define LOOK_ROOF_FIRE_H
#include "village_look.h"

struct Sim;

/* after look_wood_collect: its parts go behind those of the wood */
void look_roof_fire_collect(VillageLook *look, const struct Sim *sim);
#endif
