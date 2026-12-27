/* deer_pose: between the two files of a deer's gait: deer_gait.c, which sets its hooves, and
 * deer_pose.c, which puts the trunk over them, the head before it and the legs between. For these
 * two only. */
#ifndef DEER_POSE_H
#define DEER_POSE_H
#include "deer_gait.h"

/* Lengths as parts of the height of the withers, by eye from drawings of the skeleton. */
#define HIP_UP 0.80f
#define ELBOW_UP 0.56f
#define HALF_TRUNK 0.35f /* the middle to the hips, and to the elbows */
#define HIND_APART 0.11f
#define FORE_APART 0.095f

typedef struct {
    Vec3 fwd, left;
    float speed_mps, rate_hz;
    float dt_s;
    const Terrain *terrain;
} Going;

/* 0..1: how far its fore and its hind part have gone down to lie */
float deer_fore_down(const DeerGait *gait);
float deer_hind_down(const DeerGait *gait);
/* all joints, from the hooves and the values that whoever moves it asks for */
void deer_pose_put(DeerGait *gait, const DeerMotion *motion, const DeerBearing *bearing,
                   const Going *going);
#endif
