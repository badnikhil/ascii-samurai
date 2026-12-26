/* look_deer: the herd as the 3D picture shows it: where the pipes of each run in this picture, and
 * which coat the year has put on them. */
#ifndef LOOK_DEER_H
#define LOOK_DEER_H
#include "deer_mesh.h"

struct LookFrom;
struct LookScene;

typedef struct {
    DeerForms forms; /* owned */
    DeerPipe pipes[DEER_MAX][DEER_PIPES];
    int32_t count[DEER_KINDS]; /* so many of each kind, one kind after the other */
    float summer;              /* 0..1: of the red coat with its white spots */
} LookDeer;

MUST_CHECK bool look_deer_init(LookDeer *deer);
void look_deer_shutdown(LookDeer *deer);
/* those near enough to be seen; and what they darken of the ground */
void look_deer_collect(struct LookScene *look, const struct LookFrom *from);
#endif
