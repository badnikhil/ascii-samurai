/* fight_feet: when a foot leaves the ground in a fight and where it comes down. One that stands
 * does not move at all. */
#ifndef FIGHT_FEET_H
#define FIGHT_FEET_H
#include <stdbool.h>

#include "stance.h"
#include "terrain.h"

typedef struct {
    Vec3 from, to;          /* of the ankle over the ground */
    float from_rad, to_rad; /* the way the toes point */
    float step_s, left_s;   /* the step takes so long, and so much of it is left; 0: it stands */
} FighterFoot;

typedef struct {
    Vec3 hips;
    Vec2 hips_mps, wanted_mps;
    float face_rad;
    bool cuts;
    Vec2 cut_way;
    float hurry;
} FeetWish;

void fight_feet_step(FighterFoot foot[SIDE_COUNT], const FeetWish *wish, const BodyBuild *build,
                     const Terrain *terrain, float dt_s);
/* the hips there, or as near as the legs allow */
Vec2 fight_feet_hold(const FighterFoot foot[SIDE_COUNT], Vec2 hips, const BodyBuild *build);
StanceFoot fight_foot_now(const FighterFoot *foot);
#endif
