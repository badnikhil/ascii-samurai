/* look_skim: what the 3D picture shows of skipping stones: the loose ones at the water, the one in
 * her hand or on its way, the drops where it touched the water, and a ring for each touch in the
 * field of look_rings. */
#ifndef LOOK_SKIM_H
#define LOOK_SKIM_H
#include <stdbool.h>
#include <stdint.h>

#include "mat4.h"
#include "must_check.h"
#include "skim.h"
#include "solid_mesh.h"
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
    /* PERF: the loose stones, built anew only when others lie there */
    SolidMesh shore; /* owned; places from shore_from */
    Vec3 shore_from;
    LooseStone built[SHORE_STONES]; /* what `shore` shows */
    int32_t built_count;
    uint32_t shore_made; /* the number of this building, 0: none yet */
    uint32_t rung;       /* Skim.touched, in the last picture */
} LookSkim;

MUST_CHECK bool look_skim_init(LookSkim *skim);
void look_skim_shutdown(LookSkim *skim);
void look_skim_collect(struct LookScene *look, const struct LookFrom *from);
#endif
