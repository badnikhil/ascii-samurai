/* look_blow_flying: what flies off when a blade meets something, as letters of the 3D picture. All
 * of it follows from how long ago that was; nothing is stored. */
#ifndef LOOK_BLOW_FLYING_H
#define LOOK_BLOW_FLYING_H
#include "bandits.h"
#include "look_scene.h"

struct Sim;

/* Sparks off stone, splinters off wood: letters thrown from where the blade hit. */
void look_blow_add_sparks(LookScene *look, const BlowMark *mark, Vec3 from, float alpha);
/* where a man comes down: a low ring of it goes out, slows and hangs for a moment */
void look_blow_add_dust(LookScene *look, const BanditKnock *knock, uint32_t seed, float alpha);
/* A blade that is stopped between two fingers: a short flash, then sparks: long thin streaks the
 * way the steel went, falling as they cool. And the ring of the blow throws drops out of the water.
 */
void look_blow_add_catch(LookScene *look, const struct Sim *sim);
#endif
