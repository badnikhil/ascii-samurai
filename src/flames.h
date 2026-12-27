/* flames: all that burns loose, asked as one: how near it is, how hot, and whether it touches a
 * thing. For whoever keeps out of its way and for whatever may catch fire. */
#ifndef FLAMES_H
#define FLAMES_H
#include "grass_fire.h"

typedef struct { /* borrowed */
    const GrassFire *grass;
    Vec2 wind_mps;
} Flames;

bool flames_any(const Flames *flames);
/* does one of them reach that place in the world */
bool flames_touch(const Flames *flames, const Terrain *terrain, Vec3 at);
#endif
