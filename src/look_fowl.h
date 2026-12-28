/* look_fowl: the birds (fowl.h) as the 3D picture shows them: how each holds body, head, wings and
 * feet at the moment of the picture. fowl.glsl makes the form from these few numbers. */
#ifndef LOOK_FOWL_H
#define LOOK_FOWL_H
#include <stdint.h>

#include "fowl.h"
#include "mat4.h"

struct LookFrom;
struct LookScene;

typedef struct {  /* as fowl.glsl reads it; places from the picture's origin */
    Vec4 middle;  /* of its body; w: FowlKind */
    Vec4 ahead;   /* unit, along its back; w: a number of its own, 0..1 */
    Vec4 up;      /* unit, out of its back; w: how wide its tail is spread, 0..1 */
    Vec4 head;    /* the middle of its head; w: how long its neck runs in a curve, m */
    Vec4 faces;   /* unit, along its bill; w: 0 its wings are folded .. 1 open */
    Vec4 wing;    /* how far arm and hand are lifted, rad; how far the hand is drawn back, 0..1;
                     w: how far the trailing edge lags, -1..1 */
    Vec4 feet[2]; /* left and right; w: 1 the leg is seen */
} FowlMark;

typedef struct LookFowl {
    FowlMark marks[FOWL_MAX];
    int32_t count;
} LookFowl;

void look_fowl_collect(struct LookScene *look, const struct LookFrom *from);
#endif
