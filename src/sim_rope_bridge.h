/* sim_rope_bridge: the rope bridge in the world: her steps load it and it takes her along, her
 * blade and her arrows part its ropes, its planks become loose wood. */
#ifndef SIM_ROPE_BRIDGE_H
#define SIM_ROPE_BRIDGE_H
#include "sim.h"

/* Over the gorge below the waterfall, if the island has one. After its trees are planted and before
 * trees_settle: those that stand where one gets on it are taken out. */
void sim_rope_bridge_lay(Sim *sim);
/* before the bodies' step, and right after it */
void sim_rope_bridge_step(Sim *sim);
void sim_rope_bridge_hold(Sim *sim);
/* with the other things that a blade and arrows meet */
void sim_rope_bridge_struck(Sim *sim);
/* of the pace that the keys ask for: 1 on firm ground, less on wet planks */
float sim_rope_bridge_pace(const Sim *sim);
/* her hand to the rope while the deck throws her about; how much of her left arm that takes */
float sim_rope_bridge_reach(Sim *sim);
#endif
