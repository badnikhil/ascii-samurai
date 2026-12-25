/* stance: a posture of the whole body written down the way a fight is thought of: where the hips
 * are, how the trunk is turned and leans, where each foot stands, where the sword is. The joints
 * follow from that, for a body of any build. It has no time in it: whoever moves somebody gives a
 * stance for every step. */
#ifndef STANCE_H
#define STANCE_H
#include "skeleton.h"
#include "thrown_katana.h"

typedef struct {
    Vec3 at; /* on the ground, under the ankle of the foot that stands flat */
    float yaw_rad;
    float heel_m; /* the heel is so far up; the ball of the foot stays */
} StanceFoot;

typedef struct { /* a hand that holds no hilt */
    Vec3 wrist;
    BodyAxes axes; /* fwd along the fingers, up out of the palm */
} StanceHand;

typedef struct {
    Vec3 hips;                   /* JOINT_PELVIS */
    float pelvis_rad, chest_rad; /* the ways they face */
    Vec2 lean;                   /* of the trunk, tangents over the ground: x east, y north */
    float head_rad, bow, tilt;   /* the way the head faces; tangents, forward and to the left */
    bool on_heels;               /* her legs are somebody else's (hero_sit.h) */
    StanceFoot foot[SIDE_COUNT];
    KatanaPose sword[SIDE_COUNT]; /* in that hand */
    float grip[SIDE_COUNT];       /* 0 the hand is where `hand` says .. 1 it is on the hilt */
    bool both;                    /* the left hand too is on the sword of the right one */
    StanceHand hand[SIDE_COUNT];
    float left_back; /* her left elbow: 0 hangs down .. 1 is drawn back, for a hand at the hip */
} Stance;

/* from the guard back along the hilt to the middle of a fist */
#define STANCE_RIGHT_GRIP_M 0.055f
#define STANCE_LEFT_GRIP_M 0.22f

/* Sets the joints and the axes, not `prev`. Returns by how much the arm or leg that lacks most
 * does not reach: 0 for a posture that can be held. */
float stance_pose(const Stance *stance, const BodyBuild *build, Skeleton *body);
#endif
