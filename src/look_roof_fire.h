/* look_roof_fire: houses on fire as the 3D picture draws them: their faces in small parts, each as
 * far gone as the cells of roof_fire.h under it, and the frame that comes to light as the straw
 * thins. Flames and light are in look_flames.h. */
#ifndef LOOK_ROOF_FIRE_H
#define LOOK_ROOF_FIRE_H
#include <stdbool.h>
#include <stdint.h>

#include "village_look.h"

struct Sim;

/* after look_wood_collect: its parts go behind those of the wood */
void look_roof_fire_collect(VillageLook *look, const struct Sim *sim);
/* the straw over the lamp of its room is gone, and the lamp with it */
bool look_roof_fire_took_lamp(const struct Sim *sim, int32_t house);
#endif
