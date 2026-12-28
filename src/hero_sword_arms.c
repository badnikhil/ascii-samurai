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
static const Vec3 ELBOW_RESTS = { -0.70f, 0.71f, 0 };
#define RESTS_DOWN_M 0.34f /* her hand from the mouth of the sheath: by her hip, the arm hangs */

typedef struct {
    Vec3 palm;    /* where it should be */
    float weight; /* 0 the walking arm .. 1 there */
    float hangs;  /* 0 .. 1: at rest by her hip, the elbow out from her side */
} Grasp;

static Vec3 round_her(const BodyAxes *chest, Vec3 from, Vec3 to, float share);
static void move_arm(Skeleton *body, int32_t side, Grasp grasp);
static Vec3 elbow_side(const BodyAxes *chest, int32_t side, Vec3 arm);

void hero_sword_put_hands(const HeroSword *sword, Skeleton *body) {
    const Vec3 to_tip = sword->axes.fwd, base = sword->sweep.base;
    const Vec3 right = vec3_sub(base, vec3_scale(to_tip, RIGHT_GRIP_M));
    const Vec3 left = vec3_sub(base, vec3_scale(to_tip, LEFT_GRIP_M));
    const float on_hilt = fmaxf(sword->channel[SWORD_LEFT], 0);
    const float on_mouth = fmaxf(sword->channel[SWORD_LEFT_MOUTH], 0) * (1 - sword->left_busy);
    move_arm(body, SIDE_RIGHT, (Grasp){ right, sword->channel[SWORD_RIGHT], 0 });
    if (on_hilt + on_mouth > 0) {
        const float share = on_mouth / (on_hilt + on_mouth);
        /* as she draws it goes up to the mouth, where the thumb pushes the guard, and stays there
         * while the sword is out */
        const float rests =
            sword->moves ? clampf(1 - sword->channel[SWORD_RIGHT], 0, 1) * share : 0;
        const Vec3 on_sheath =
            vec3_add(sword->sheath.mouth, vec3_scale(sword->sheath.to_tip, rests * RESTS_DOWN_M));
        const Vec3 palm = round_her(&body->chest, left, on_sheath, share);
        move_arm(body, SIDE_LEFT, (Grasp){ palm, on_hilt + on_mouth, rests });
    }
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

/* A hand goes from one place to another round in front of her: the straight way can lead past her
 * shoulder, and her elbow would have to whip about. */
static Vec3 round_her(const BodyAxes *chest, Vec3 from, Vec3 to, float share) {
    const float ahead_m = HAND_AHEAD_M * 4 * share * (1 - share);
    return vec3_add(vec3_lerp(from, to, share), vec3_scale(chest->fwd, ahead_m));
}

/* from where the arm is towards the grasp, as far as its weight says */
static void move_arm(Skeleton *body, int32_t side, Grasp grasp) {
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
