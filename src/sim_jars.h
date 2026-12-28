/* sim_jars: a part of sim.c: what strikes the jars and stone lanterns of the village (jars.h,
 * stone_lantern.h): her blade, arrows, thrown stones, falling wood, the horse and she herself. */
#ifndef SIM_JARS_H
#define SIM_JARS_H
#include "sim.h"

/* slot 13, before sim_wood_step: what falls has still the speed that it comes with */
void sim_jars_step(Sim *sim);
/* before wood_step: falling wood or a shoulder sets the parts of a lantern of stone loose */
void sim_jars_feel_lanterns(Sim *sim, const WoodAround *around);
/* An arrow meets that jar at `at`; out: unit, back to where it came from. True: it stays in it. */
bool sim_jars_shot(Sim *sim, Arrow *arrow, int32_t prop, Vec3 at, Vec3 out);
/* where a shot at that jar is worth it: at each hole a little lower; false: it is none, or dry */
bool sim_jars_mark(const Sim *sim, int32_t prop, Vec3 *out);
#endif
