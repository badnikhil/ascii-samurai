/* look_house: what the 3D picture shows of the house she goes into (house.h): the flames in its
 * hearth, and how it opens. The camera looks in from the south-west and from above: while she is
 * inside, the roof goes up out of the picture like a lid, and the south and the west wall sink into
 * the ground to the height of a knee. The south wall comes up again when she is far enough behind
 * it to be seen over it: then her shadow is on its paper. Nothing fades. For light and shadow the
 * house stays whole. */
#ifndef LOOK_HOUSE_H
#define LOOK_HOUSE_H
#include "mat4.h"
#include "vec.h"

struct LookFrom;
struct LookScene;

typedef struct { /* cutaway.glsl. All 0: nothing moves */
    Vec4 house;  /* its walls: west, south, east, north, from the origin */
    Vec4 moves;  /* the height of its ground; metres up of the roof, down of the south and west wall */
} LookCut;

void look_house_collect(struct LookScene *look, const struct LookFrom *from);
#endif
