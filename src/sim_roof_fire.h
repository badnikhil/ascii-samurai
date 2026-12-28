/* sim_roof_fire: what sets the thatch of a house on fire (an arrow that burns, sparks of whatever
 * burns under its eaves), what a burning house lights below, and its timbers as they fall in. */
#ifndef SIM_ROOF_FIRE_H
#define SIM_ROOF_FIRE_H
#include "sim.h"

void sim_roof_fire_step(Sim *sim);
RoofFireAround sim_roof_around(Sim *sim);
/* a small flame is held to that place for dt_s: nothing happens where no thatch is */
void sim_roof_touch(Sim *sim, Vec3 at, float dt_s);
/* the thatch over that place catches at once, if there is any and it is dry */
void sim_light_roof(Sim *sim, Vec2 at_m);
#endif
