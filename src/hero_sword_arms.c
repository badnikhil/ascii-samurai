#include "hero_sword_arms.h"

#include "hero_sword_axes.h"
#include "hero_sword_place.h"

#define PALM_M (0.5f * HAND_M) /* the middle of the fist from the wrist */
#define ARM_REACH_M (0.995f * (UPPER_ARM_M + FOREARM_M) + PALM_M)
#define ARM_FOLDED_M (1.05f * (UPPER_ARM_M - FOREARM_M)) /* shoulder to wrist at the least */
/* a palm passes the shoulder no nearer than this: with the arm folded further the elbow whips */
#define ARM_NEAR_M (1.15f * ARM_FOLDED_M + PALM_M)
#define HAND_AHEAD_M 0.2f
#define REACH_ROUNDS 4 /* pulls towards one shoulder, then the other */
/* the elbows hang down and a little out when the arms are held out in front */
static const Vec3 ELBOWS_TO = { 0, 0.45f, -1 };
static const Vec3 ELBOW_RESTS = { -0.70f, 0.45f, -0.55f };
/* With both hands on it the hilt does not lie along her right forearm, or the left one were inside
 * that sleeve: it stands off by the sine of 30 degrees, to the side where it is, or when it is on
 * none, to the one from which her left hand comes. */
#define HILT_OFF_FOREARM 0.5f
#define DRAWN_TO_LEFT 0.5f
static const Vec3 LEFT_HAND_COMES = { 0.45f, 0.89f, 0 };

typedef struct {
    Vec3 palm;    /* where it should be */
    float weight; /* 0 the walking arm .. 1 there */
    float hangs;  /* 0 .. 1: at rest by her hip, the elbow out from her side */
} HandPlace;

static Vec3 wrist_behind(Vec3 shoulder, Vec3 palm);
static Vec3 elbow_for(const Skeleton *body, int32_t side, Vec3 palm);
static Vec3 round_her(const BodyAxes *chest, Vec3 from, Vec3 to, float share);
static void move_arm(Skeleton *body, int32_t side, HandPlace grasp);
static Vec3 elbow_side(const BodyAxes *chest, int32_t side, Vec3 arm);

void hero_sword_put_hands(const HeroSword *sword, Skeleton *body) {
    const Vec3 to_tip = sword->axes.fwd, base = sword->sweep.base;
    const Vec3 right = vec3_sub(base, vec3_scale(to_tip, RIGHT_GRIP_M));
    const Vec3 left = vec3_sub(base, vec3_scale(to_tip, LEFT_GRIP_M));
    const float on_hilt = fmaxf(sword->channel[SWORD_LEFT], 0);
    const float on_mouth = fmaxf(sword->channel[SWORD_LEFT_MOUTH], 0) * (1 - sword->left_busy);
    move_arm(body, SIDE_RIGHT, (HandPlace){ right, sword->channel[SWORD_RIGHT], 0 });
    if (on_hilt + on_mouth > 0) {
        const float share = on_mouth / (on_hilt + on_mouth);
        /* the right one takes the hilt: it goes down to the mouth and its thumb pushes the guard */
        const float rests =
            sword->moves ? (1 - clampf(sword->channel[SWORD_RIGHT], 0, 1)) * share : 0;
        const Vec3 up_hilt = vec3_scale(sword->sheath.to_tip, -rests * HAND_RESTS_UP_M);
        const Vec3 on_sheath = vec3_add(sword->sheath.mouth, up_hilt);
        const Vec3 palm = round_her(&body->chest, left, on_sheath, share);
        move_arm(body, SIDE_LEFT, (HandPlace){ palm, on_hilt + on_mouth, rests });
    }
}

SwordArm hero_sword_arm(const Skeleton *body, Vec3 base, const BodyAxes *sword) {
    const Vec3 shoulder = body->joint[JOINT_SHOULDER + SIDE_RIGHT];
    const Vec3 palm = vec3_sub(base, vec3_scale(sword->fwd, RIGHT_GRIP_M));
    const Vec3 elbow = elbow_for(body, SIDE_RIGHT, palm);
    const Vec3 upper = vec3_norm(vec3_sub(elbow, shoulder));
    const Vec3 fore = vec3_norm(vec3_sub(wrist_behind(shoulder, palm), elbow));
    const BodyAxes forearm = axes_along(fore, upper);
    return (SwordArm){ against(&body->chest, upper),
                       acosf(clampf(vec3_dot(upper, fore), -1, 1)),
                       axes_against(&forearm, sword) };
}

SwordHold hero_sword_off_forearm(const Skeleton *body, SwordHold hold, float left_holds) {
    const float least = HILT_OFF_FOREARM * clampf(left_holds, 0, 1);
    const Vec3 palm = vec3_sub(hold.base, vec3_scale(hold.axes.fwd, RIGHT_GRIP_M));
    const Vec3 to_elbow = vec3_norm(vec3_sub(elbow_for(body, SIDE_RIGHT, palm), palm));
    const Vec3 hilt = vec3_scale(hold.axes.fwd, -1);
    const float along = vec3_dot(hilt, to_elbow);
    const Vec3 off = vec3_sub(hilt, vec3_scale(to_elbow, along));
    const float missing = least * least - vec3_dot(off, off);
    if (along <= 0 || missing <= 0) {
        return hold;
    }
    const Vec3 left = body_axes_vector(&body->chest, LEFT_HAND_COMES);
    const Vec3 square = vec3_sub(left, vec3_scale(to_elbow, vec3_dot(left, to_elbow)));
    const Vec3 aside = vec3_norm(vec3_add(off, vec3_scale(square, DRAWN_TO_LEFT)));
    const float on = vec3_dot(off, aside);
    const Vec3 stands_off = vec3_add(off, vec3_scale(aside, sqrtf(on * on + missing) - on));
    const Vec3 now = vec3_add(stands_off, vec3_scale(to_elbow, sqrtf(1 - least * least)));
    hold.axes = axes_along(vec3_scale(now, -1), hold.axes.up);
    hold.base = vec3_add(palm, vec3_scale(hold.axes.fwd, RIGHT_GRIP_M));
    return hold;
}

Vec3 hero_sword_pull_into_reach(const HeroSword *sword, const Skeleton *body, Vec3 base) {
    const float holds[SIDE_COUNT] = { sword->channel[SWORD_LEFT], sword->channel[SWORD_RIGHT] };
    static const float GRIP_M[SIDE_COUNT] = { LEFT_GRIP_M, RIGHT_GRIP_M };
    for (int32_t i = 0; i < REACH_ROUNDS * SIDE_COUNT; i++) {
        const int32_t side = i % SIDE_COUNT;
        const Vec3 palm = vec3_sub(base, vec3_scale(sword->axes.fwd, GRIP_M[side]));
        const Vec3 arm = vec3_sub(palm, body->joint[JOINT_SHOULDER + side]);
        const float away_m = fmaxf(vec3_len(arm), 1e-6f);
        const float held_m = clampf(away_m, ARM_NEAR_M, ARM_REACH_M);
        const float off = 1 - held_m / away_m; /* above 0 too far, below 0 too near */
        base = vec3_sub(base, vec3_scale(arm, off * clampf(holds[side], 0, 1)));
    }
    return base;
}

static Vec3 wrist_behind(Vec3 shoulder, Vec3 palm) {
    return vec3_sub(palm, vec3_scale(vec3_norm(vec3_sub(palm, shoulder)), PALM_M));
}

static Vec3 elbow_for(const Skeleton *body, int32_t side, Vec3 palm) {
    const Vec3 shoulder = body->joint[JOINT_SHOULDER + side], wrist = wrist_behind(shoulder, palm);
    return limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M },
                             elbow_side(&body->chest, side, vec3_norm(vec3_sub(palm, shoulder))));
}

/* A hand goes from one place to another round in front of her: the straight way can lead past her
 * shoulder, and her elbow would have to whip about. */
static Vec3 round_her(const BodyAxes *chest, Vec3 from, Vec3 to, float share) {
    const float ahead_m = HAND_AHEAD_M * 4 * share * (1 - share);
    return vec3_add(vec3_lerp(from, to, share), vec3_scale(chest->fwd, ahead_m));
}

/* from where the arm is towards the grasp, as far as its weight says */
static void move_arm(Skeleton *body, int32_t side, HandPlace grasp) {
    const float weight = clampf(grasp.weight, 0, 1);
    if (weight == 0) {
        return;
    }
    Vec3 *joint = body->joint;
    const Vec3 shoulder = joint[JOINT_SHOULDER + side], was = joint[JOINT_WRIST + side];
    const Vec3 arm = vec3_norm(vec3_sub(grasp.palm, shoulder));
    const Vec3 was_fist = vec3_norm(vec3_sub(joint[JOINT_HAND + side], was));
    const Vec3 was_elbow = vec3_sub(joint[JOINT_ELBOW + side], shoulder);
    const Vec3 fist = vec3_norm(vec3_lerp(was_fist, arm, weight));
    const Vec3 there = vec3_sub(grasp.palm, vec3_scale(arm, PALM_M));
    /* on its way the hilt may pass close by her shoulder or just out of reach: then the fist gives
     * way for a moment, not the bones */
    const Vec3 way = vec3_sub(round_her(&body->chest, was, there, weight), shoulder);
    const Vec3 now = vec3_norm(way);
    const float away_m = clampf(vec3_len(way), ARM_FOLDED_M, ARM_REACH_M - PALM_M);
    const Vec3 wrist = vec3_add(shoulder, vec3_scale(now, away_m));
    const Vec3 rests = { ELBOW_RESTS.x, ELBOW_RESTS.y * side_sign(side), ELBOW_RESTS.z };
    const Vec3 to = vec3_lerp(elbow_side(&body->chest, side, now),
                              body_axes_vector(&body->chest, rests), grasp.hangs);
    const Vec3 elbow = vec3_lerp(vec3_norm(was_elbow), to, weight);
    joint[JOINT_ELBOW + side] =
        limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, elbow);
    joint[JOINT_WRIST + side] = wrist;
    joint[JOINT_HAND + side] = vec3_add(wrist, vec3_scale(fist, HAND_M));
}

/* ELBOWS_TO goes round with the arm as it is raised or swung from straight ahead: down for an arm
 * in front, back for one that hangs, forward for one above her head. */
static Vec3 elbow_side(const BodyAxes *chest, int32_t side, Vec3 arm) {
    const Vec3 way = against(chest, arm);
    const Vec3 to = { ELBOWS_TO.x, ELBOWS_TO.y * side_sign(side), ELBOWS_TO.z };
    const Vec3 half = { 1 + way.x, way.y, way.z };
    const float along = vec3_dot(way, to) / fmaxf(1 + way.x, 0.05f);
    return body_axes_vector(chest, vec3_norm(vec3_sub(to, vec3_scale(half, along))));
}
