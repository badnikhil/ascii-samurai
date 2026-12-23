/* hero_pose: the posture that goes with a moment of the stride: how the pelvis sways, drops and
 * turns, how the chest turns against it, where arms and head are. Pure functions of the gait's
 * state; the feet are placed by hero_gait.c. */
#ifndef HERO_POSE_H
#define HERO_POSE_H
#include "hero_gait.h"

typedef struct {    /* a stride at some speed */
    float rate_hz;  /* strides (two steps) per second */
    float length_m; /* over the ground, per stride */
    float duty;     /* the part of the stride each foot is on the ground */
} Stride;

/* JOINT_PELVIS and the axes of the trunk; `at` is HeroMotion.pos */
void hero_pose_trunk(HeroGait *gait, Vec3 at, Stride stride);
/* The hips above the ground she stands on at `phase` of the stride, before the legs are asked whether
 * they reach. */
float hero_pose_hip_height(const HeroGait *gait, Stride stride, float phase);
Vec3 hero_pose_hip(const Skeleton *body, int32_t side);
/* every other joint, from the pelvis and the ankles */
void hero_pose_limbs(HeroGait *gait);
#endif
