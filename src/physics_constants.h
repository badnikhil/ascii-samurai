/* physics_constants: the SI constants more than one system needs, each named
 * once. GRAVITY_MPS2 is in world.h. */
#ifndef PHYSICS_CONSTANTS_H
#define PHYSICS_CONSTANTS_H

/* dry air at sea level, 15 C, 101 325 Pa (ISO 2533 standard atmosphere) */
#define AIR_DENSITY_KGM3 1.225f
/* fresh water, rounded: 999.97 at 4 C, 998.2 at 20 C */
#define WATER_DENSITY_KGM3 1000.0f
/* water against air at 20 C */
#define WATER_SURFACE_TENSION_NPM 0.0728f
/* dry air at 20 C */
#define SOUND_SPEED_MPS 343.0f
#endif
