/* sim_fireworks: the battery on the shore of the lake, across the water from the village. She
 * lights the next shell with a key (ACT_FIREWORK) when she stands at it; on the last night of the
 * year a show of a minute runs by itself, and its last five burst at midnight. After dark the
 * village comes out to watch, and the first bang scares the deer and the horse. */
#ifndef SIM_FIREWORKS_H
#define SIM_FIREWORKS_H
#include "sim.h"

/* on an island with a lake and a village, before its people */
void sim_fireworks_lay(Sim *sim);
void sim_fireworks_step(Sim *sim, const Input *in); /* before the villagers */
/* one goes up now: for takes. As fireworks_shoot */
void sim_fireworks_shoot(Sim *sim, FireworkForm form, float up_m, float aside_deg);
Vec2 sim_fireworks_seen_at(const Sim *sim); /* over this place most of them burst */
Festival sim_festival(const Sim *sim); /* what the villagers know of it */
/* her hand at the fuse, as knocker_hand: into the stance before the gait, and after it */
void sim_fireworks_stance(const Sim *sim, HeroStance *stance);
void sim_fireworks_reach(Sim *sim);
#endif
