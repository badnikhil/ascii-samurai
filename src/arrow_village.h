/* arrow_village: what of the village stands in the way of an arrow, by the very faces that are
 * drawn: the solid shapes she walks round are too coarse, an arrow flies between two canes. */
#ifndef ARROW_VILLAGE_H
#define ARROW_VILLAGE_H
#include "sim.h"

typedef struct {
    float share; /* of the way, 0..1 */
    int32_t prop; /* of Village.props; -1: a house */
    uint8_t stuff; /* FaceStuff */
    Vec3 out;      /* unit: back to where the arrow came from, square to the face */
    const WoodPiece *piece; /* of what was cut or burns, or NULL */
} VillageHit;

/* the first of the props, whole or in pieces, between `from` and from + by */
bool arrow_meets_prop(const Sim *sim, Vec3 from, Vec3 by, VillageHit *out);
/* the first wall or roof */
bool arrow_meets_house(const Sim *sim, Vec3 from, Vec3 by, VillageHit *out);
/* does it belong to what the two above answer for? */
bool arrow_knows_collider(const Sim *sim, ColliderId id);
/* the post whose lantern's cord the arrow cuts on that way, with either side of its broad head;
 * -1: none */
int32_t arrow_meets_cord(const Sim *sim, Vec3 from, Vec3 by);
/* it goes through the flame of the lantern of that prop */
bool arrow_meets_flame(const Sim *sim, int32_t prop, Vec3 from, Vec3 by);
/* the post that prop is, or NULL */
const LanternPost *arrow_post_of(const Village *village, int32_t prop);
#endif
