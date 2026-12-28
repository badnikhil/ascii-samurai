/* flames: all that burns loose, the grass (grass_fire.h), wooden things (wood_burn.h) and houses
 * (roof_fire.h), asked as one: how near it is, how hot, and whether it touches a thing. Burning banners (banner_fire.h) are
 * only near: they are too high to heat anybody. For whoever keeps out of its way
 * and for whatever may catch fire. */
#ifndef FLAMES_H
#define FLAMES_H
#include "grass_fire.h"

struct BannerFires;
struct RoofFires;
struct Wood;

typedef struct { /* borrowed */
    const GrassFire *grass;
    const struct Wood *wood;
    const struct BannerFires *banners;
    const struct RoofFires *roofs;
    Vec2 wind_mps;
} Flames;

bool flames_any(const Flames *flames);
/* the way from the nearest of them to that place, 0: there are none within reach_m */
Vec2 flames_way_off(const Flames *flames, Vec2 at_m, float reach_m);
/* as grass_fire_heat_at */
GrassFireHeat flames_heat_at(const Flames *flames, Vec2 at_m);
/* does one of them reach that place in the world; those of houses are too high up */
bool flames_touch(const Flames *flames, const Terrain *terrain, Vec3 at);
#endif
