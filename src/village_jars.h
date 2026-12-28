/* village_jars: what stands about a village and breaks instead of being cut: jars of clay by the
 * well and the houses, and lanterns of stone by the paths. Their shapes and their places; what
 * happens to them is jars.h and stone_lantern.h. */
#ifndef VILLAGE_JARS_H
#define VILLAGE_JARS_H
#include "trees.h"
#include "village.h"

/* litres that go into a jar, to just under its rim */
#define WATER_JAR_L 78.0f
#define RICE_JAR_L 40.0f
#define SAKE_JAR_L 13.0f

extern const VillageProp VILLAGE_WATER_JAR, VILLAGE_RICE_JAR, VILLAGE_SAKE_JAR,
    VILLAGE_STONE_LANTERN;

/* After everything else that is solid is there; they become solid too. */
void village_jars_stand(Village *village, MappedLand land, const Trees *trees,
                        Colliders *colliders);
bool prop_is_jar(const VillageProp *what);
/* Its wall, seen from its middle along `way`, a unit vector; from that middle. Through its open
 * mouth: the nearest place of its rim, and true in *out_open. */
Vec3 jar_wall_at(const VillageProp *what, Vec3 way, bool *out_open);
#endif
