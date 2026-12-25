/* hero_feet: the two feet of the gait. Each stands still where it was put down and rolls from heel
 * to ball, or swings to where the next step is to land; never out of reach of its hip. hero_gait.c
 * says when, and lowers the hips for them. */
#ifndef HERO_FEET_H
#define HERO_FEET_H
#include "hero_gait.h"
#include "hero_pose.h"

typedef struct { /* what one step of the gait works with */
    const HeroMotion *motion;
    const EntitySurroundings *around;
    float dt_s, speed_mps;
    bool creeps; /* slower than any walk: she steps only when she has to */
    Stride stride;
    Stride posture; /* the stride her hips move by: of the speed she has felt so far */
} GaitStep;

/* standing where it belongs when she stands still */
void hero_foot_stand(HeroGait *gait, const GaitStep *now, int32_t side);
/* one step; the pelvis is where it will stay in this step */
void hero_foot_step(HeroGait *gait, const GaitStep *now, int32_t side);
/* so near its place that she need not step to it, when she stands still */
bool hero_foot_is_home(const HeroGait *gait, const GaitStep *now, int32_t side);
/* the one that strikes next or has just done so */
Side hero_leading_side(const HeroGait *gait);
bool hero_foot_is_behind(const HeroGait *gait, int32_t side); /* its own hip */
/* What it takes for the leg to reach its foot from where the hips are now: a planted one, up on its
 * ball if it is left behind, or the place where one is about to come down, flat: that is what comes
 * after the heel. */
float hero_foot_sink_wanted(const HeroGait *gait, const GaitStep *now, int32_t side);
#endif
