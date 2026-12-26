#include "skim_pose.h"

#include <math.h>

#include "fnv.h"

#define DEG (PI_F / 180)
#define HOLDS_AT 0.72f /* along the hand, from the wrist: between thumb and first finger */
#define ARM_MOST_M (0.985f * (UPPER_ARM_M + FOREARM_M))
#define ARM_FOLDED_M 0.16f
#define WEIGHS_S 2.6f /* so long she weighs a new stone in her hand */
#define WEIGHS_TIMES 3
#define WEIGHS_ASIDE_RAD (42 * DEG)
#define WEIGHS_UP_RAD (28 * DEG)
#define WEIGHS_RAD (9 * DEG)
#define FOLLOWS_S 0.20f /* so far behind the key she is while she winds up */

/* By eye, after films of people who skip stones: side on, the weight on the leg behind, the arm low
 * and far back, bent; then the arm goes round nearly level, stretched as the stone leaves it. */
/* clang-format off */
static const float POSTURE[][SKIM_CHANNELS] = {
    /*                  hips       chest      lean   sink   split    around     raised    reach  wrist     arm  left                                 */
    [POSTURE_FREE]   = { 0,         0,        0,     0,     0,       -20 * DEG, -60 * DEG, 0.48f, 0,         0,   60 * DEG, -60 * DEG, 0.48f, 0,     0 },
    [POSTURE_BENT]   = { 12 * DEG,  22 * DEG, 1.05f, 0.40f, -0.34f,  -5 * DEG,  -60 * DEG, 0.50f, 0,         1,   15 * DEG, -50 * DEG, 0.40f, 0.6f,  1 },
    [POSTURE_HOLDS]  = { 0,         0,        0.02f, 0.02f, 0,       -12 * DEG, -52 * DEG, 0.34f, 25 * DEG,  1,   60 * DEG, -60 * DEG, 0.48f, 0,     0 },
    [POSTURE_WOUND]  = { -42 * DEG, -72 * DEG, 0.12f, 0.24f, -0.70f, -82 * DEG, -20 * DEG, 0.40f, -48 * DEG, 1,   58 * DEG, -14 * DEG, 0.46f, 0.9f,  0 },
    [POSTURE_THROWN] = { 34 * DEG,  58 * DEG, 0.44f, 0.25f, -0.70f,   38 * DEG, -12 * DEG, 0.46f, 40 * DEG,  1,  118 * DEG, -52 * DEG, 0.36f, 0.9f,  0 },
};
/* of the throw: when each part sets out and how long it takes */
static const struct { float from_s, takes_s; } SWINGS[SKIM_CHANNELS] = {
    [SKIM_PELVIS] = { 0, 0.32f },         [SKIM_CHEST] = { 0.05f, 0.43f },
    [SKIM_LEAN] = { 0, 0.30f },           [SKIM_SINK] = { 0, 0.20f },
    [SKIM_SPLIT] = { 0, 0.30f },          [SKIM_AROUND] = { 0.05f, 0.43f },
    [SKIM_RAISED] = { 0.05f, 0.34f },     [SKIM_REACH] = { 0.06f, 0.14f },
    [SKIM_WRIST] = { 0.14f, 0.12f },      [SKIM_ARM] = { 0, 0.05f },
    [SKIM_LEFT_AROUND] = { 0, 0.30f },    [SKIM_LEFT_RAISED] = { 0, 0.30f },
    [SKIM_LEFT_REACH] = { 0, 0.25f },     [SKIM_LEFT_ARM] = { 0, 0.10f },
    [SKIM_TO_STONE] = { 0, 0.05f },
};
/* clang-format on */
/* At the release the arm is low and stretched, whatever it does before and after. */
#define LOW_RAISED (-43 * DEG)

typedef struct {
    float around, raised, reach_m, wrist, weight;
} ArmWay;

static float left_s(Posture to, int32_t channel, float since_s);
static void go_on(Glide *channel, float to, float in_s, float dt_s);
static void put_arm(Skeleton *body, int32_t side, ArmWay way);
static ArmWay way_to(const Skeleton *body, Vec3 stone);

void skim_pose_step(SkimPose *pose, Posture to, float since_s, float wound, float dt_s) {
    for (int32_t i = 0; i < SKIM_CHANNELS; i++) {
        Glide *channel = &pose->channel[i];
        float goal = POSTURE[to][i];
        if (to == POSTURE_WOUND) {
            goal = lerpf(POSTURE[POSTURE_HOLDS][i], goal, wound);
        }
        if (to == POSTURE_HOLDS && since_s < WEIGHS_S) { /* out to her side, up and down */
            const float turn = TAU_F * since_s / WEIGHS_S, out = 0.5f - 0.5f * cosf(turn);
            goal += i == SKIM_AROUND ? -WEIGHS_ASIDE_RAD * out
                    : i == SKIM_RAISED
                        ? out * (WEIGHS_UP_RAD + WEIGHS_RAD * sinf(WEIGHS_TIMES * turn))
                        : 0;
        }
        if (to == POSTURE_THROWN && since_s < SWINGS[i].from_s) { /* not yet: it comes to rest */
            const float in_s = SWINGS[i].from_s - since_s;
            go_on(channel, channel->at + 0.5f * channel->vel * in_s, in_s, dt_s);
            continue;
        }
        if (to == POSTURE_THROWN && since_s < SKIM_RELEASE_S) {
            goal = i == SKIM_REACH ? ARM_MOST_M : i == SKIM_RAISED ? LOW_RAISED : goal;
        }
        go_on(channel, goal, left_s(to, i, since_s), dt_s);
    }
}

static float left_s(Posture to, int32_t channel, float since_s) {
    switch (to) {
    case POSTURE_WOUND: return fmaxf(FOLLOWS_S, 0.45f - since_s);
    case POSTURE_BENT: return SKIM_BEND_S - since_s;
    case POSTURE_THROWN:
        if (channel == SKIM_REACH || channel == SKIM_RAISED) {
            return (since_s < SKIM_RELEASE_S ? SKIM_RELEASE_S : SKIM_FLING_S) - since_s;
        }
        return SWINGS[channel].from_s + SWINGS[channel].takes_s - since_s;
    default: return SKIM_RECOVER_S - since_s;
    }
}

/* the way of least jerk from what it does now, asked anew in every step */
static void go_on(Glide *channel, float to, float in_s, float dt_s) {
    if (in_s <= dt_s) {
        *channel = (Glide){ to, 0, 0 };
        return;
    }
    const Glide from = { channel->at, channel->vel * in_s, channel->acc * in_s * in_s };
    const Glide next = glide_axis(from, to, 0, dt_s / in_s);
    *channel = (Glide){ next.at, next.vel / in_s, next.acc / (in_s * in_s) };
}

void skim_pose_stance(const SkimPose *pose, HeroStance *stance) {
    const Glide *at = pose->channel;
    stance->pelvis_rad += at[SKIM_PELVIS].at;
    stance->chest_rad += at[SKIM_CHEST].at;
    stance->lean += at[SKIM_LEAN].at;
    stance->sink_m += at[SKIM_SINK].at;
    stance->split_m += at[SKIM_SPLIT].at;
    stance->steady = fmaxf(stance->steady, clampf(at[SKIM_LEFT_ARM].at, 0, 1));
}

void skim_pose_arms(const SkimPose *pose, Skeleton *body, Vec3 stone) {
    const Glide *at = pose->channel;
    ArmWay right = { at[SKIM_AROUND].at, at[SKIM_RAISED].at, at[SKIM_REACH].at, at[SKIM_WRIST].at,
                     at[SKIM_ARM].at };
    const float to_stone = clampf(at[SKIM_TO_STONE].at, 0, 1);
    if (to_stone > 0) {
        const ArmWay there = way_to(body, stone);
        right.around = lerpf(right.around, there.around, to_stone);
        right.raised = lerpf(right.raised, there.raised, to_stone);
        right.reach_m = lerpf(right.reach_m, there.reach_m, to_stone);
    }
    put_arm(body, SIDE_RIGHT, right);
    put_arm(body, SIDE_LEFT,
            (ArmWay){ at[SKIM_LEFT_AROUND].at, at[SKIM_LEFT_RAISED].at, at[SKIM_LEFT_REACH].at, 0,
                      at[SKIM_LEFT_ARM].at });
}

Vec3 skim_pose_hand(const Skeleton *body, float alpha) {
    return vec3_lerp(skeleton_joint_at(body, joint_of(JOINT_WRIST, SIDE_RIGHT), alpha),
                     skeleton_joint_at(body, joint_of(JOINT_HAND, SIDE_RIGHT), alpha), HOLDS_AT);
}

uint32_t skim_pose_hash(const SkimPose *pose) {
    return fnv1a_bytes(FNV1A_OFFSET_BASIS, pose->channel, sizeof pose->channel);
}

/* the angles go round her upright, not round her chest: bent over, she still swings level */
static BodyAxes round_her(const Skeleton *body) {
    const Vec3 fwd = vec3_norm((Vec3){ body->chest.fwd.x, body->chest.fwd.y, 0 });
    return (BodyAxes){ fwd, { -fwd.y, fwd.x, 0 }, { 0, 0, 1 } };
}

static ArmWay way_to(const Skeleton *body, Vec3 stone) {
    const BodyAxes axes = round_her(body);
    const Vec3 arm = vec3_sub(stone, body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)]);
    const float level_m = hypotf(arm.x, arm.y), far_m = vec3_len(arm);
    return (ArmWay){ atan2f(vec3_dot(arm, axes.left), vec3_dot(arm, axes.fwd)),
                     atan2f(arm.z, level_m), far_m - HOLDS_AT * HAND_M, 0, 1 };
}

static void put_arm(Skeleton *body, int32_t side, ArmWay way) {
    const float weight = clampf(way.weight, 0, 1);
    if (weight == 0) {
        return;
    }
    const BodyAxes axes = round_her(body);
    Vec3 *joint = body->joint;
    const Vec3 shoulder = joint[JOINT_SHOULDER + side];
    const float level = cosf(way.raised), hand = way.around + way.wrist;
    const Vec3 arm = body_axes_vector(
        &axes, (Vec3){ level * cosf(way.around), level * sinf(way.around), sinf(way.raised) });
    const Vec3 fingers =
        body_axes_vector(&axes, (Vec3){ level * cosf(hand), level * sinf(hand), sinf(way.raised) });
    const float reach_m = clampf(way.reach_m, ARM_FOLDED_M, ARM_MOST_M);
    const Vec3 was = joint[JOINT_WRIST + side];
    const Vec3 was_fingers = vec3_sub(joint[JOINT_HAND + side], was);
    const Vec3 was_elbow = vec3_sub(joint[JOINT_ELBOW + side], shoulder);
    Vec3 to =
        vec3_sub(vec3_lerp(was, vec3_add(shoulder, vec3_scale(arm, reach_m)), weight), shoulder);
    const float far_m = vec3_len(to);
    to = vec3_scale(to, clampf(far_m, ARM_FOLDED_M, ARM_MOST_M) / fmaxf(far_m, 1e-4f));
    joint[JOINT_WRIST + side] = vec3_add(shoulder, to);
    /* her elbow hangs, and stays behind the hand that swings */
    const Vec3 hangs = body_axes_vector(&axes, (Vec3){ -0.55f, 0.25f * side_sign(side), -0.80f });
    joint[JOINT_ELBOW + side] = limb_middle_joint(shoulder, joint[JOINT_WRIST + side],
                                                  (LimbLengths){ UPPER_ARM_M, FOREARM_M },
                                                  vec3_lerp(vec3_norm(was_elbow), hangs, weight));
    joint[JOINT_HAND + side] =
        vec3_add(joint[JOINT_WRIST + side],
                 vec3_scale(vec3_norm(vec3_lerp(vec3_norm(was_fingers), fingers, weight)), HAND_M));
}
