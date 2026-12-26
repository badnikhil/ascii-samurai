/* skim_pose: her body as she picks up a stone and throws it from the side. It is all of the throw
 * that is posture; recorded movement can take its place here. Hips, shoulders, arm and wrist follow
 * each other: each part is fastest when the one before it slows down, and the last one, the hand,
 * gets the speed of all. */
#ifndef SKIM_POSE_H
#define SKIM_POSE_H
#include <stdint.h>

#include "glide.h"
#include "hero_gait.h"
#include "skeleton.h"

typedef enum {
    SKIM_PELVIS, /* rad to the left of the way she faces, as HeroStance */
    SKIM_CHEST,
    SKIM_LEAN,
    SKIM_SINK,
    SKIM_SPLIT,
    /* the right arm, against her chest: rad to the left, rad up; metres from shoulder to wrist; the
     * hand turned to the left against the arm; 0 the walking arm .. 1 this one */
    SKIM_AROUND,
    SKIM_RAISED,
    SKIM_REACH,
    SKIM_WRIST,
    SKIM_ARM,
    /* the left one keeps the balance */
    SKIM_LEFT_AROUND,
    SKIM_LEFT_RAISED,
    SKIM_LEFT_REACH,
    SKIM_LEFT_ARM,
    SKIM_TO_STONE, /* 0..1: the right hand is on the stone that lies there */
    SKIM_CHANNELS
} SkimChannel;

typedef enum { POSTURE_FREE, POSTURE_BENT, POSTURE_HOLDS, POSTURE_WOUND, POSTURE_THROWN } Posture;

#define SKIM_BEND_S 0.62f    /* until her hand is at the stone */
#define SKIM_RELEASE_S 0.20f /* from the key let go until the stone leaves her hand */
#define SKIM_FLING_S 0.42f   /* and until her arm has swung out */
#define SKIM_RECOVER_S 0.75f

typedef struct {
    Glide channel[SKIM_CHANNELS]; /* per second */
} SkimPose;

/* one step on the way to a posture that began since_s ago; wound: 0..1 how far she winds up */
void skim_pose_step(SkimPose *pose, Posture to, float since_s, float wound, float dt_s);
/* before the gait's step: what is hers of the stance comes on top of what is there */
void skim_pose_stance(const SkimPose *pose, HeroStance *stance);
/* after it: her arms; stone: where it lies */
void skim_pose_arms(const SkimPose *pose, Skeleton *body, Vec3 stone);
/* the middle of what she holds in her right hand */
Vec3 skim_pose_hand(const Skeleton *body, float alpha);
uint32_t skim_pose_hash(const SkimPose *pose);
#endif
