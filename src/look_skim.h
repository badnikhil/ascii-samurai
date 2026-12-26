/* look_skim: what the 3D picture shows of skipping stones: the loose ones at the water, the one in
 * her hand or on its way, and where the water was touched, for the rings and drops. */
#ifndef LOOK_SKIM_H
#define LOOK_SKIM_H
#include <stdint.h>

#include "mat4.h"
#include "skim.h"
#include "vec.h"

struct LookFrom;
struct LookScene;

typedef struct {
    Vec4
        touch[SKIM_TOUCHES]; /* place from the origin; how long ago, s; how strong, 1: a hard one */
    Vec4 way[SKIM_TOUCHES];  /* of the stone, m/s; the height of the water from the origin */
    int32_t count;
    float moon; /* 0..1: how much of its light is on the water */
} LookSkim;

void look_skim_collect(struct LookScene *look, const struct LookFrom *from);
#endif
