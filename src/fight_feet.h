/* fight_feet: where the feet of a fighter are. One that stands does not move at all; one that steps
 * goes low over the ground to where it is needed, and never both at once. The hips belong to
 * whoever carries them (fighter.c): these feet go after them, and catch them when they fall. */
#ifndef FIGHT_FEET_H
#define FIGHT_FEET_H
#include <stdbool.h>

#include "stance.h"
#include "terrain.h"

#define RUNS_FROM_MPS 1.6f /* faster than that nobody walks */

typedef struct {
    Vec3 from, to;          /* of the ankle over the ground */
    float from_rad, to_rad; /* the way the toes point */
    float step_s, left_s;   /* the step takes so long, and so much of it is left; 0: it stands */
    bool went_last;         /* of the two */
    bool leads;             /* chosen to go first; the other one follows */
} FighterFoot;

typedef struct {
    Vec3 hips;
    Vec2 hips_mps, wanted_mps;
    float face_rad;
    bool cuts; /* the front foot goes to cut_to, at once, and stays there as long as this holds */
    /* A place in the world. One who runs v fast needs 0.35 m + 0.35 s * v from his hips to it, or
     * he overruns it: then he steps on after his weight. */
    Vec2 cut_to;
    float hurry; /* 0 calm .. 1 as fast as he can */
} FeetWish;

/* on guard over `at`: the right foot ahead, the left heel light */
void fight_feet_begin(FighterFoot foot[SIDE_COUNT], const BodyBuild *build, const Terrain *terrain,
                      Vec2 at, float face_rad);
void fight_feet_step(FighterFoot foot[SIDE_COUNT], const FeetWish *wish, const BodyBuild *build,
                     const Terrain *terrain, float dt_s);
/* for stance_pose, on its way or standing */
StanceFoot fight_foot_now(const FighterFoot *foot, int32_t side);
static inline bool fight_foot_stands(const FighterFoot *foot) {
    return foot->left_s <= 0;
}
/* so high over its ground the hip joint can be when the foot stands `off` from below it; one that
 * stays behind goes up on its ball */
float fight_foot_lets_m(Vec2 off, Vec2 fwd, const BodyBuild *build);
/* the hips as near to there as the legs that stand reach, at that height in the world */
Vec2 fight_feet_hold(const FighterFoot foot[SIDE_COUNT], Vec2 hips, float hips_z, float face_rad,
                     const BodyBuild *build);
/* The place nearest to `want` that the ground can push him from: between heel and ball of the foot
 * that stands, or between both. Only that moves hips h over the ground (fight_feet_push). */
Vec2 fight_feet_press(const FighterFoot foot[SIDE_COUNT], Vec2 want, const BodyBuild *build);
/* Where to press so that the weight is over the right foot at the right time: over the one that
 * stays before the other is lifted, between both when that comes down. */
Vec2 fight_feet_press_for(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                          const BodyBuild *build);
/* what that press gives the hips, m/s2; add to it whatever else pushes them */
Vec2 fight_feet_push(Vec3 hips, Vec2 press, const BodyBuild *build);
/* where hips that nobody holds come to rest over */
Vec2 fight_feet_falls_to(const Vec3 *hips, Vec2 hips_mps, const BodyBuild *build);
/* No step reaches there any more: he goes down. */
bool fight_feet_are_lost(const FighterFoot foot[SIDE_COUNT], const FeetWish *wish,
                         const BodyBuild *build);
#endif
