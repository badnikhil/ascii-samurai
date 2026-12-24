/* lane_pine: a pine of characters. Its needles are strokes that point away from the end of a twig,
 * its bark is letters in rows. Each stands whole or is not there at all. */
#ifndef LANE_PINE_H
#define LANE_PINE_H
#include "solid_mesh.h"

/* Adds it to a set, with the foot of its trunk at foot_m. */
void pine_grow(SolidMesh *mesh, Vec3 foot_m);
#endif
