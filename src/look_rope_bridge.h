/* look_rope_bridge: the rope bridge in the picture: planks with their grain and ropes as rows of
 * rope signs, as faces of the village's program, where the ropes hang at this moment. */
#ifndef LOOK_ROPE_BRIDGE_H
#define LOOK_ROPE_BRIDGE_H
#include "rope_bridge.h"
#include "village_look.h"

/* after look_wood_collect; alpha: between the last two steps */
void look_rope_bridge_collect(VillageLook *look, const RopeBridge *bridge, const Terrain *terrain,
                              float alpha);
#endif
