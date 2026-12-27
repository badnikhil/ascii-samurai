/* horse_way: how a horse gets to her over the island when she whistles: round water that is too deep
 * for it, cliffs, trees and houses. Looked for once for each whistle, on a net of posts round her. */
#ifndef HORSE_WAY_H
#define HORSE_WAY_H
#include "biomes.h"
#include "colliders.h"

#define HORSE_WAY_POINTS 96
#define HORSE_WAY_APART_M 2.0f /* from one point to the next, or a little more aslant */

typedef struct {
    Vec2 point[HORSE_WAY_POINTS];
    int32_t count, next; /* it is on its way to that one; next == count: it is there */
    bool ends_short; /* the last one is not where she whistled but the nearest place a horse gets to */
} HorseWay;

/* From where it stands. False when no way leads there nor near there, or it is farther off than some
 * 80 m. */
bool horse_way_find(HorseWay *out, MappedLand land, const Colliders *colliders, Vec2 from_m,
                    Vec2 to_m);
/* From a place of its own choice, for a horse that nobody has seen yet: the nearest one more than
 * 44 m of way from her that land, houses or trees hide from her eyes. In the open, where nothing
 * hides one, as far off behind her back as there is one; faces_rad: the way she looks. */
bool horse_way_from_afar(HorseWay *out, MappedLand land, const Colliders *colliders, Vec2 to_m,
                         float faces_rad);
#endif
