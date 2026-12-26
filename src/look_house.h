/* look_house: what the 3D picture shows of the house she goes into (house.h): the flames in its
 * hearth, and the cut. The camera looks in from the south-west and from above, so while she is
 * inside all that stands between them, the roof and the upper part of the south and west walls, is
 * not drawn. Nothing fades: a level cut sinks through the house and lays it open, and rises again
 * when she leaves. For light and shadow the house stays whole. */
#ifndef LOOK_HOUSE_H
#define LOOK_HOUSE_H
#include "mat4.h"
#include "vec.h"

struct LookFrom;
struct LookScene;

typedef struct { /* cutaway.glsl; places from the origin. All 0: nothing is cut */
    Vec4 in;     /* west of x and south of y all over w is cut away; it ends east of z */
    Vec4 room;   /* where it ends in the east and north, and its floor */
    Vec4 out;    /* and begins east of x and north of y, ends at north z; over w all is cut */
} LookCut;

void look_house_collect(struct LookScene *look, const struct LookFrom *from);
#endif
