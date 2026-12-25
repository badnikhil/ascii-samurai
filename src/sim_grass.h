/* sim_grass: a part of sim.c: how the bodies, her legs and feet and her blade meet the grass, and
 * what the grass is for them. */
#ifndef SIM_GRASS_H
#define SIM_GRASS_H
#include "sim.h"

enum { GRASS_LENGTHS = UINT8_MAX + 1 }; /* the values of the field of lengths, cm */

/* the ground by the length of its grass: a material for each centimetre */
SurfaceQuery sim_surface_by_grass(const Grass *grass, SurfaceProps out_lawns[GRASS_LENGTHS]);
/* Of the hero it is her legs and hips that push the grass aside, not the capsule that the other
 * bodies feel, and the feet that are down that tread on it. */
void sim_bodies_touch_grass(Sim *sim);
/* In a blow the sword knows its way itself; on any other way, out of the sheath, it only pushes. */
void sim_blade_meets_grass(Sim *sim);
/* and not on something solid that lies there */
bool sim_stands_on_terrain(const Sim *sim, const Entity *e);
#endif
