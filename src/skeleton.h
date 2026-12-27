/* skeleton: the 22 joints of a person, her proportions and the geometry every posture shares:
 * turned body axes, a limb of two bones bent to reach a point, the centre of mass. It knows no gait
 * and no view. Joints are world positions in metres; `prev` is where they were a step ago, for
 * render interpolation. */
#ifndef SKELETON_H
#define SKELETON_H
#include <stdbool.h>
#include <stdint.h>

#include "vec.h"

/* An adult woman. Segment lengths are fractions of the stature (Drillis and Contini 1966, as in
 * Winter, Biomechanics and Motor Control of Human Movement). */
#define STATURE_M 1.65f
#define HIP_HEIGHT_M (0.530f * STATURE_M)
#define ANKLE_HEIGHT_M (0.039f * STATURE_M)
#define THIGH_M (0.245f * STATURE_M) /* hip height 0.530 less knee height 0.285 */
#define SHANK_M (0.246f * STATURE_M) /* knee height 0.285 less ankle height 0.039 */
#define UPPER_ARM_M (0.186f * STATURE_M)
#define FOREARM_M (0.146f * STATURE_M)
#define HAND_M (0.108f * STATURE_M)
/* the joint; 0.818 of the stature is the top of the shoulder, 4 cm above it */
#define SHOULDER_HEIGHT_M (0.818f * STATURE_M - 0.040f)
/* Between the joints, not the outlines: a woman's femoral head lies 88 mm from the midline. */
#define HALF_HIPS_M 0.088f
#define HALF_SHOULDERS_M 0.142f
/* along the sole from the point under the ankle */
#define HEEL_BACK_M 0.05f
#define BALL_AHEAD_M 0.125f
#define TOE_AHEAD_M (0.152f * STATURE_M - HEEL_BACK_M) /* a foot is 0.152 of the stature long */
/* the trunk, standing: pelvis at hip height, then up the spine */
#define WAIST_TO_PELVIS_M 0.255f
#define WAIST_TO_NECK_M 0.275f
#define NECK_TO_HEAD_M 0.135f /* to the middle of the skull */

typedef enum { SIDE_LEFT, SIDE_RIGHT, SIDE_COUNT } Side;

/* The lengths above for whoever walks as she does with another body. */
typedef struct {
    float hip_m, ankle_m, thigh_m, shank_m;
    float upper_arm_m, forearm_m, hand_m;
    float half_hips_m, half_shoulders_m;
    float heel_back_m, ball_ahead_m, toe_ahead_m;
    float to_waist_m, to_neck_m, to_head_m; /* up the spine, each from the one before */
    float shoulder_over_neck_m;
    float step; /* the length of a step against hers of the same legs and speed */
} BodyBuild;
extern const BodyBuild HER_BUILD;
/* the same person larger or smaller */
BodyBuild body_build_scaled(const BodyBuild *build, float times);

typedef enum {
    JOINT_PELVIS, /* midway between the hip joints */
    JOINT_WAIST,  /* the lowest ribs, where the trunk turns against the pelvis */
    JOINT_NECK,
    JOINT_HEAD, /* the middle of the skull */
    /* pairs, the left one first: joint_of(JOINT_KNEE, SIDE_RIGHT) */
    JOINT_SHOULDER,
    JOINT_ELBOW = JOINT_SHOULDER + SIDE_COUNT,
    JOINT_WRIST = JOINT_ELBOW + SIDE_COUNT,
    JOINT_HAND = JOINT_WRIST + SIDE_COUNT, /* the finger tips */
    JOINT_HIP = JOINT_HAND + SIDE_COUNT,
    JOINT_KNEE = JOINT_HIP + SIDE_COUNT,
    JOINT_ANKLE = JOINT_KNEE + SIDE_COUNT,
    JOINT_BALL = JOINT_ANKLE + SIDE_COUNT, /* of the foot, on its sole: the toes bend here */
    JOINT_TOE = JOINT_BALL + SIDE_COUNT,   /* the tip of the toes, on the sole */
    JOINT_COUNT = JOINT_TOE + SIDE_COUNT
} Joint;

typedef struct { /* unit vectors at right angles */
    Vec3 fwd, left, up;
} BodyAxes;

typedef struct { /* what a hand does on the thing it reached; the joints end in a line */
    Vec3 palm;   /* unit: out of it, square to the fingers or nearly */
    float cups;  /* 0 the fingers lie flat .. 1 bent round something */
    float share; /* 0 it hangs loose .. 1 as said */
} HandShape;

typedef struct {
    Vec3 joint[JOINT_COUNT], prev[JOINT_COUNT];
    HandShape hand[SIDE_COUNT], hand_prev[SIDE_COUNT];
    BodyAxes pelvis, chest, head; /* which way the parts of the trunk face */
    BodyAxes head_prev;           /* the joints do not tell which way it faces */
} Skeleton;

typedef struct {
    float upper_m, lower_m;
} LimbLengths;

static inline Joint joint_of(Joint left_one, int32_t side) {
    return (Joint)((int32_t)left_one + side);
}

/* +1 for the left, -1 for the right: which way along BodyAxes.left */
static inline float side_sign(int32_t side) {
    return side == SIDE_LEFT ? 1.0f : -1.0f;
}

static inline Vec3 skeleton_joint_at(const Skeleton *s, Joint joint, float alpha) {
    return vec3_lerp(s->prev[joint], s->joint[joint], alpha);
}

/* before the joints of the next step are worked out: the present ones become `prev` */
void skeleton_begin_step(Skeleton *s);
/* The way the head faces between two steps, as skeleton_joint_at. */
BodyAxes skeleton_head_at(const Skeleton *s, float alpha);
/* square axes with exactly this `left`, and `up` as near as that allows; neither need be a unit */
BodyAxes body_axes_from(Vec3 left, Vec3 up);

/* `at` is (forward, left, up) */
static inline Vec3 body_axes_vector(const BodyAxes *axes, Vec3 at) {
    return vec3_add(vec3_add(vec3_scale(axes->fwd, at.x), vec3_scale(axes->left, at.y)),
                    vec3_scale(axes->up, at.z));
}

/* upright along `up` (need not be a unit vector, not level), facing heading_rad as far as that
 * allows, then rolled: a positive roll lifts the left side */
BodyAxes body_axes(Vec3 up, float heading_rad, float roll_rad);

/* Where the middle joint of a limb goes that starts at `root` and reaches `end`, bending towards
 * `pole` (any length, not along the limb). An end out of reach straightens the limb towards it,
 * so whoever places the end keeps it within reach if the bones are to keep their lengths. */
Vec3 limb_middle_joint(Vec3 root, Vec3 end, LimbLengths bones, Vec3 pole);

/* `share` 0: as `from` .. 1: as it is. Knees and elbows bend between: no bone gets shorter. */
void skeleton_come_from(Skeleton *body, const Skeleton *from, float share);

typedef struct {
    Vec3 wrist, fingers; /* where the wrist belongs; the way the fingers point, unit */
    Vec3 pole;           /* the side her elbow bends to */
    float share;         /* 0 the arm stays as it is .. 1 it is there */
    Vec3 palm;           /* as HandShape; 0: the hand stays loose */
    float cups;
    bool trunk_stays; /* she does not bend for it: her other hand holds something */
} ArmGoal;
/* Moves her arm from where it is towards the goal: round the shoulder, which goes first and gives a
 * little to an arm that stretches; the hand turns last. For what is out of reach she bends down.
 * Returns how far beside the goal her wrist is after all: what she carries goes there with it. */
Vec3 skeleton_reach(Skeleton *body, int32_t side, const ArmGoal *goal);

/* No arm goes through her hips: its elbow turns out until the arm passes them. Her hands stay. */
void skeleton_arms_off_hips(Skeleton *body);

/* A hand takes a thing somewhere else. On any clock, in this order: it sets out for the thing, its
 * fingers are closed on it, it opens them, it has left. The thing moves only between the middle
 * two. */
typedef struct {
    float sets_out, holds, lets_go, has_left;
} Grasp;
/* 0 the hand is elsewhere .. 1 closed on the thing */
float grasp_hand(const Grasp *grasp, float now);
/* 0 the thing lies where it was .. 1 it is where it was to go */
float grasp_carried(const Grasp *grasp, float now);

/* of the present joints, by the mass and the centre of each segment */
Vec3 skeleton_com(const Skeleton *s);
#endif
