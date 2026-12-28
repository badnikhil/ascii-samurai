/* look_jars: what is left of broken jars in the 3D picture: shards and heaps of rice as faces of the
 * village with letters on them, and as loose letters the water that bursts out, the jets out of the
 * holes of arrows, and grains on their way down. */
#ifndef LOOK_JARS_H
#define LOOK_JARS_H
#include "sim.h"
#include "village_look.h"

struct LookScene;

/* after look_wood_collect; alpha: between the last two steps */
void look_jars_collect(VillageLook *look, const Sim *sim, float alpha);
/* with the letters of look_blow */
void look_jars_add_letters(struct LookScene *look, const Sim *sim, float alpha);
#endif
