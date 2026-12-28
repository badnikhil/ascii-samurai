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
#define THROW_MOMENTS 128
#define THROW_LONG_S 2.6f /* as recorded; the hand is fastest at THROW_LEAVES_S */
#define THROW_LEAVES_S 1.43f
#define THROW_WOUND_S 0.80f /* and farthest back */

typedef struct { /* how somebody goes, against those who were recorded: 1 is as they did */
    float left_arm, right_arm; /* so much of their swing */
    float hips, rise;          /* of what hips and breast do in a stride, and of their way up */
    float rest;                /* of the shifting from leg to leg of who stands */
    float rest_arms;           /* 0: the arms of who stands hang as in a table */
    float steps;               /* so long */
    float lower_m;             /* the hips, on softer knees */
    float soles;               /* so far a sole tips as it comes down and leaves; less: it glides */
    float turn_sinks;          /* metres per radian: the knees give as the body turns on them */
    float shoulders_s;         /* after the head they turn in this time */
    float neck_rad;            /* the head turns so far from the way he goes, breast and all */
    float run_elbows;          /* so far out from the body, running */
    float run_trunk;           /* 0: of the recorded run only the arms are used */
    float kicks;               /* running, the heel comes up so far, in lengths of the leg; 0: by
                                * the speed, as far as a hakama lets it */
} WalkManner;
extern const WalkManner HER_MANNER, FOLK_MANNER;

typedef struct {
    WalkManner manner;
    WalkMoment at[WALK_MOMENTS], run[WALK_MOMENTS];
    WalkMoment rest[REST_MOMENTS]; /* standing, over REST_LONG_S: her weight goes from leg to leg */
    WalkMoment sweep[SWEEP_MOMENTS]; /* a hand goes along a wall from before her out to her right */
    WalkMoment thrown[THROW_MOMENTS]; /* from the side, over THROW_LONG_S */
    Clip kneel; /* from her feet down on her right knee, and up again */
} HeroWalk;

/* NULL when the clip is not there (said on stderr) or no memory is left */
HeroWalk *hero_walk_learn(const WalkManner *manner);
void hero_walk_forget(HeroWalk *walk); /* NULL is allowed */
WalkMoment hero_walk_at(const HeroWalk *walk, float phase); /* 0 .. 1 */
WalkMoment hero_stride_at(const HeroWalk *walk, float phase, float run); /* 0 walks .. 1 runs */
WalkMoment hero_sweep_at(const HeroWalk *walk, float share); /* 0 its beginning .. 1 its end */
WalkMoment hero_throw_at(const HeroWalk *walk, float time_s);
/* standing, so long after she came to a stop; there and back again without an end */
WalkMoment hero_rest_at(const HeroWalk *walk, float stands_s);
#endif
