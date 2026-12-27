/* sim_hero: a part of sim.c: her in the simulation. The input moves her, or the fight does, and her
 * body, her sword and her clothes follow. */
#ifndef SIM_HERO_H
#define SIM_HERO_H
#include "sim.h"

/* the stone leaves the hand when the key is let go */
void sim_hero_apply_throw(Sim *sim, const Input *in);
/* she as she sets out on the step; zeroed without a hero */
Entity sim_hero_apply_input(Sim *sim, const Input *in, const SurfaceQuery *surface);
void sim_hero_step_bow(Sim *sim, const Input *in);
void sim_hero_carry_body(Sim *sim);
void sim_hero_end_step(Sim *sim, const Entity *before);
/* the water where a body like hers is */
HeroWater sim_water_round(const Sim *sim, const Entity *hero);
/* slot 7: her joints, the sword, the clothes and the bandits */
void sim_hero_body_step(Sim *sim, const FallWater *water);
#endif
