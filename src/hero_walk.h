/* hero_walk: how a real woman carries hips, breast and arms through a stride, from a recorded clip.
 * Her feet, her speed and when she steps are the gait's as ever. */
#ifndef HERO_WALK_H
#define HERO_WALK_H
#include "skeleton.h"

#define WALK_MOMENTS 48 /* through a stride; the left heel comes down at the first */

typedef struct { /* floats only. Angles as in body_axes, against the way she goes */
    float pelvis_yaw, pelvis_roll, chest_yaw, chest_roll;
    float sway_m, rise_m;                     /* of the hips, from their middle: to her left, up */
    Vec3 upper[SIDE_COUNT], fore[SIDE_COUNT]; /* where the arms point, against her chest */
} WalkMoment;

#define REST_MOMENTS 96
#define REST_LONG_S 12.0f

typedef struct {
    WalkMoment at[WALK_MOMENTS];
    WalkMoment rest[REST_MOMENTS]; /* standing, over REST_LONG_S: her weight goes from leg to leg */
} HeroWalk;

/* NULL when the clip is not there (said on stderr) or no memory is left; free() it */
HeroWalk *hero_walk_learn(void);
WalkMoment hero_walk_at(const HeroWalk *walk, float phase); /* 0 .. 1 */
/* standing, so long after she came to a stop; there and back again without an end */
WalkMoment hero_rest_at(const HeroWalk *walk, float stands_s);
#endif
