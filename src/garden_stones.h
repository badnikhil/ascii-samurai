/* garden_stones: field stones for any set of the 3D picture. */
#ifndef GARDEN_STONES_H
#define GARDEN_STONES_H
#include <stdint.h>

#include "look_set.h"
#include "vec.h"

/* a flat one, and a broken one (x, y, half its breadth, height) */
void garden_flat_stone(LookSet *set, Vec3 foot, Vec3 size, int32_t seed);
void garden_boulder(LookSet *set, Vec4 at_size, int32_t seed);
#endif
