/* villager_door: the door that a villager slides open to go out or in, as the 3D view draws it: a
 * leaf before the wall of his house, and the dark behind it into which he goes. Shut it is not
 * there: then the house's own door is seen. */
#ifndef VILLAGER_DOOR_H
#define VILLAGER_DOOR_H
#include "solid_mesh.h"
#include "village_ways.h"

/* open: 0..1 */
void villager_door_add(SolidMesh *mesh, const House *house, float open, Vec3 origin);
#endif
