/* sim_arrows: a part of sim.c: the arrows in the world (arrows.h). Wood, straw and soil hold one,
 * stone throws it off, paper lets it through, a cord is cut, water swallows it; one that burns
 * lights what the rules of fire let burn. Who sees one come near takes fright; it hits nobody. */
#ifndef SIM_ARROWS_H
#define SIM_ARROWS_H
#include "sim.h"

/* way: unit; burns_s: so long its tip still burns, or 0 */
void sim_arrows_shoot(Sim *sim, Vec3 tip, Vec3 way, float mps, float burns_s);
void sim_arrows_step(Sim *sim);
/* fire goes through the air there, as with an arrow that burns: cloth on that way catches */
void sim_arrows_burn_through(Sim *sim, Vec3 from, Vec3 to);
#endif
