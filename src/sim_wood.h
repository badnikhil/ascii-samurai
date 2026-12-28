/* sim_wood: a part of sim.c: her blade and the wooden things of the village (wood.h). */
#ifndef SIM_WOOD_H
#define SIM_WOOD_H
#include "sim.h"
#include "wood_bolt.h"

/* slot 13, after the step of her sword */
void sim_wood_step(Sim *sim);
/* lightning in that tree, or in a pole */
void sim_wood_strike_tree(Sim *sim, int32_t tree);
void sim_wood_strike_pole(Sim *sim, const WoodStem *pole);
/* An arrow has cut the cord of the lantern on that post: it falls, with all that follows. */
void sim_wood_cut_cord(Sim *sim, int32_t post);
/* wood_leave_parts with what is around now */
bool sim_wood_leave_parts(Sim *sim, int32_t number, WoodPiece *parts, int32_t count,
                          const WoodShove *shove);
/* or gone through its paper: it swings */
void sim_wood_push_lantern(Sim *sim, int32_t post, Vec2 push_radps);
#endif
