/* flat_cloth: a net of cloth as it hangs, spread out on a table: where each of its points lies
 * there. What bends both ways has no flat place without some pull; that is shared out evenly. Used
 * once, when a garment is cut, so that the signs on it are nowhere larger or smaller than
 * elsewhere. */
#ifndef FLAT_CLOTH_H
#define FLAT_CLOTH_H
#include <stdint.h>

#include "vec.h"

#define FLAT_CLOTH_POINTS 1200

typedef struct {
    int32_t cols, rows;
    int32_t held;        /* so many points of the first row stay where they are put */
    const Vec3 *points;  /* cols * rows */
    const float *larger; /* by row: it takes up so much more room on the table than it has */
} FlatNet;

/* `flat` holds a first guess, not folded over itself, and gets the places. */
void flat_cloth_lay(const FlatNet *net, Vec2 *flat);
#endif
