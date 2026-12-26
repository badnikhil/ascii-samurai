/* look_skim: what the 3D picture shows of skipping stones: the loose ones at the water, the one in
 * her hand or on its way, the drops where it touched the water, and a ring for each touch in the
 * field of look_rings. */
#ifndef LOOK_SKIM_H
#define LOOK_SKIM_H
#include <stdint.h>

#include "mat4.h"
#include "skim.h"
#include "vec.h"

struct LookFrom;
struct LookScene;

#define SKIM_TRAIL 12

typedef struct {
    Vec4
        touch[SKIM_TOUCHES]; /* place from the origin; how long ago, s; how strong, 1: a hard one */
    Vec4 way[SKIM_TOUCHES];  /* of the stone, m/s; the height of the water from the origin */
    int32_t count;
    /* the stone in the air, then where it was, the newest first: place from the origin; how much of
     * the moon it throws back, 1: all; of the trail: how old, 0..1 */
    Vec4 trail[SKIM_TRAIL];
    int32_t trail_count;
    Vec3 been[SKIM_TRAIL]; /* metres in the world, one a step, a ring */
    uint32_t been_count, been_step;
    uint32_t rung; /* Skim.touched, in the last picture */
} LookSkim;

void look_skim_collect(struct LookScene *look, const struct LookFrom *from);
#endif
