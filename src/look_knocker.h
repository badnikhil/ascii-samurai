/* look_knocker: the water knocker in the 3D picture. What stands still is built once into the set
 * of the garden; the tube, the stream and the drops are laid out anew for every picture. */
#ifndef LOOK_KNOCKER_H
#define LOOK_KNOCKER_H
#include "look_set.h"
#include "water_knocker.h"

struct LookScene;

/* its frame, the stone and the spout; foot: under the axle, from the middle of the set */
void look_knocker_build(LookSet *set, Vec3 foot, Vec2 way);
/* into look->things, before anything else is in them; time_s: of the picture */
void look_knocker_collect(struct LookScene *look, const WaterKnocker *knocker, float alpha);
#endif
