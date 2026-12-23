/* rotation: turns in space as one vector: its direction is the axis, its length the angle in
 * radians, counter-clockwise seen from its tip. Such a vector can be eased to nothing, and so
 * carry a thing smoothly from the way it is held now to the way it should be held. */
#ifndef ROTATION_H
#define ROTATION_H
#include "skeleton.h"
#include "vec.h"

/* v turned by the rotation; the zero vector turns nothing */
Vec3 rotation_apply(Vec3 rotation, Vec3 v);
/* the shortest turn that takes the axes `from` to the axes `to`; at most half a turn, and for
 * exactly half a turn either of the two ways */
Vec3 rotation_between(const BodyAxes *from, const BodyAxes *to);
#endif
