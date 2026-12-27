/* hero_walk: what real people do with hips, breast and arms, from recorded clips: in a stride, at
 * rest, as a hand sweeps aside; and the whole body of one who kneels down. Her feet, her speed and
 * when she steps are the gait's as ever. */
#ifndef HERO_WALK_H
#define HERO_WALK_H
#include "clip.h"
#include "skeleton.h"

#define WALK_MOMENTS 48 /* through a stride; the left heel comes down at the first */

typedef struct { /* floats only. Angles as in body_axes, against the way she goes */
    float pelvis_yaw, pelvis_roll, chest_yaw, chest_roll;
    float sway_m, rise_m;                     /* of the hips, from their middle: to her left, up */
    Vec3 upper[SIDE_COUNT], fore[SIDE_COUNT]; /* where the arms point, against her chest */
} WalkMoment;

#define REST_MOMENTS 96
#define REST_LONG_S 12.0f
#define SWEEP_MOMENTS 24

typedef struct {
    WalkMoment at[WALK_MOMENTS], run[WALK_MOMENTS]; /* of the run only the arms are used */
    WalkMoment rest[REST_MOMENTS]; /* standing, over REST_LONG_S: her weight goes from leg to leg */
    WalkMoment sweep[SWEEP_MOMENTS]; /* a hand goes along a wall from before her out to her right */
    Clip kneel; /* from her feet down on her right knee, and up again */
} HeroWalk;

/* NULL when the clip is not there (said on stderr) or no memory is left */
HeroWalk *hero_walk_learn(void);
void hero_walk_forget(HeroWalk *walk); /* NULL is allowed */
WalkMoment hero_walk_at(const HeroWalk *walk, float phase); /* 0 .. 1 */
WalkMoment hero_run_at(const HeroWalk *walk, float phase);
WalkMoment hero_sweep_at(const HeroWalk *walk, float share); /* 0 its beginning .. 1 its end */
/* standing, so long after she came to a stop; there and back again without an end */
WalkMoment hero_rest_at(const HeroWalk *walk, float stands_s);
#endif
