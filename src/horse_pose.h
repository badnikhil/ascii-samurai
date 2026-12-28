/* horse_pose: between the two files of a horse's gait: horse_gait.c, which sets the hooves and moves
 * the trunk, and horse_pose.c, which puts all other joints. For these two only. */
#ifndef HORSE_POSE_H
#define HORSE_POSE_H
#include "horse_gait.h"

/* Parts of the height of the withers; by eye from drawings of the skeleton (Goldfinch, Ellenberger). */
#define HIP_AHEAD (-0.36f)
#define HIP_UP 0.76f
#define ELBOW_AHEAD 0.30f
#define ELBOW_UP 0.55f
#define HIND_APART 0.095f
#define FORE_APART 0.085f
#define FORE_CARRIES 0.57f /* of its weight, standing; so its mass lies there: */
#define MASS_AHEAD (FORE_CARRIES * ELBOW_AHEAD + (1 - FORE_CARRIES) * HIP_AHEAD)
#define MASS_UP 0.68f
#define NECK_LONG 0.52f

typedef struct {
    Vec3 fwd, left; /* level */
    float speed_mps, dt_s;
    const EntitySurroundings *around;
} HorseGoing;

static inline bool horse_flies(const HorseMotion *motion) {
    return motion->jump && motion->jump->does == HORSE_JUMP_FLIES;
}

void horse_pose_put(HorseGait *gait, const HorseMotion *motion, const HorseBearing *bearing,
                    const HorseGoing *going);
#endif
