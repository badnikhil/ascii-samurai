/* sleeve_arm: how a sleeve lies on her arm in this picture: its rings from the seam to the hand,
 * which way each is turned round the arm and how the bag hangs from it. No faster than cloth goes:
 * SleeveMemory (hero_drape.h) holds the picture before. */
#ifndef SLEEVE_ARM_H
#define SLEEVE_ARM_H
#include "hero_drape.h"

#define SLEEVE_SEAM_ON_ARM 0.46f /* of the upper arm: a kimono's shoulder falls that far */
#define SLEEVE_CUFF_ON_ARM 0.97f /* of the forearm: where it opens */
#define SLEEVE_BY_SEAM_M 0.047f  /* its radius round the arm at the seam */

typedef struct {              /* one ring of the sleeve where it is on the arm */
    Vec3 middle, along, down; /* down: unit, square to the arm, where it hangs */
    Vec3 bag;                 /* from the middle to the lower edge */
    Vec3 bend;                /* 1/m: towards the middle of the bow that the arm makes here */
    float share;              /* 0 at the seam .. 1 at the opening */
} SleeveRing;

typedef struct {
    SleeveRing ring[SLEEVE_RINGS];
    float long_m;   /* of the sleeve, as sewn */
    float elbow;    /* its share */
    float bent;     /* 0 a straight arm .. 1 a folded one */
    float gathered; /* 0..1: how far it has slid down an arm held up */
    float since_s;  /* since the picture before; below 0: there is none to go on from */
} SleeveArm;

void sleeve_arm_lay(const Drape *drape, int32_t side, SleeveArm *arm);
#endif
