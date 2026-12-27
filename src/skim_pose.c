#include "skim_pose.h"

#include <math.h>

#include "clip_join.h"
#include "fnv.h"
#include "hero_shape.h"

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
    /*                  hips       chest      lean   sink   split    around     raised    reach  wrist     arm  left                            to stone  palm */
    [POSTURE_FREE]   = { 0,         0,        0,     0,     0,       -20 * DEG, -60 * DEG, 0.48f, 0,         0,   60 * DEG, -60 * DEG, 0.48f, 0,     0, 0 },
    [POSTURE_BENT]   = { 12 * DEG,  22 * DEG, 1.05f, 0.40f, -0.34f,  -5 * DEG,  -60 * DEG, 0.50f, 0,         1,   15 * DEG, -50 * DEG, 0.40f, 0.6f,  1, -80 * DEG },
    [POSTURE_HOLDS]  = { 0,         0,        0.02f, 0.02f, 0,       -12 * DEG, -52 * DEG, 0.34f, 25 * DEG,  1,   60 * DEG, -60 * DEG, 0.48f, 0,     0, 60 * DEG },
    [POSTURE_WOUND]  = { -42 * DEG, -72 * DEG, 0.12f, 0.24f, -0.70f, -82 * DEG, -20 * DEG, 0.40f, -48 * DEG, 1,   58 * DEG, -14 * DEG, 0.46f, 0.9f,  0, 15 * DEG },
    [POSTURE_THROWN] = { 34 * DEG,  58 * DEG, 0.44f, 0.25f, -0.70f,   38 * DEG, -12 * DEG, 0.46f, 40 * DEG,  1,  118 * DEG, -52 * DEG, 0.36f, 0.9f,  0, 15 * DEG },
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
    [SKIM_TO_STONE] = { 0, 0.05f },       [SKIM_PALM] = { 0, 0.20f },
};
/* clang-format on */
#define SWINGS_AFTER_S 0.10f /* the table's throw is the shorter one: it sets out so much later */
#define SWINGS_RELEASE_S (SKIM_RELEASE_S - SWINGS_AFTER_S)
/* At the release the arm is low and stretched, whatever it does before and after. */
#define LOW_RAISED (-43 * DEG)
/* the recorded one, which was a throw at ease: hers is about twice as fast */
#define THROW_FAST 2.1f
#define THROW_HURRIES_S 0.25f
#define CATCHES_UP 4.0f     /* times as fast at most, when she lets go before she is wound up */
#define WOUND_CREEPS 0.05f  /* held, she goes on winding a little */
#define WOUND_CREEPS_MOST_S 0.12f
#define COMES_IN_S 0.25f
#define GOES_OUT_S 0.60f
#define WRIST_LAGS_S 0.05f /* of the clip: the hand follows the forearm */
#define HOLDS_CUPPED 0.9f
/* tangents: she who was recorded threw a ball; a stone that skips leaves the hand lower */
#define ELBOW_LOWER 0.25f
#define HAND_LOWER 0.45f

typedef struct {
    float around, raised, reach_m, wrist, weight;
} ArmWay;

static float left_s(Posture to, int32_t channel, float since_s);
static void go_on(Glide *channel, float to, float in_s, float dt_s);
static void put_arm(Skeleton *body, int32_t side, ArmWay way);
static float recorded_share(const SkimPose *pose, const HeroWalk *walk);
static ArmWay way_to(const Skeleton *body, Vec3 stone);
static void step_recorded(SkimPose *pose, Posture to, float since_s, float wound, float dt_s);
static void swing_arm(const SkimPose *pose, const HeroWalk *walk, Skeleton *body, int32_t side);
static Vec3 arm_way(const Skeleton *body, Vec3 way, float lower);
static Vec3 palm_of(const Skeleton *body, Vec3 fingers, float up_rad);

void skim_pose_step(SkimPose *pose, Posture to, float since_s, float wound, float dt_s) {
    step_recorded(pose, to, since_s, wound, dt_s);
    since_s -= to == POSTURE_THROWN ? SWINGS_AFTER_S : 0;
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
        if (to == POSTURE_THROWN && since_s < SWINGS_RELEASE_S) {
            goal = i == SKIM_REACH ? ARM_MOST_M : i == SKIM_RAISED ? LOW_RAISED : goal;
        }
        go_on(channel, goal, left_s(to, i, since_s), dt_s);
    }
}

static void step_recorded(SkimPose *pose, Posture to, float since_s, float wound, float dt_s) {
    const bool on = to == POSTURE_WOUND || to == POSTURE_THROWN;
    pose->recorded += clampf((float)on - pose->recorded, -dt_s / GOES_OUT_S, dt_s / COMES_IN_S);
    if (to == POSTURE_THROWN) {
        const ClipPace pace = { THROW_LEAVES_S, SKIM_RELEASE_S, THROW_FAST, 1, THROW_HURRIES_S };
        pose->clip_s = fminf(clip_pace_time(&pace, since_s), pose->clip_s + CATCHES_UP * dt_s);
    } else if (to == POSTURE_WOUND) {
        pose->clip_s =
            THROW_WOUND_S * wound + fminf(WOUND_CREEPS * since_s, WOUND_CREEPS_MOST_S);
    } else {
        pose->clip_s += pose->recorded > 0 ? dt_s : 0;
    }
}

static float left_s(Posture to, int32_t channel, float since_s) {
    switch (to) {
    case POSTURE_WOUND: return fmaxf(FOLLOWS_S, 0.45f - since_s);
    case POSTURE_BENT: return SKIM_BEND_S - since_s;
    case POSTURE_THROWN:
        if (channel == SKIM_REACH || channel == SKIM_RAISED) {
            return (since_s < SWINGS_RELEASE_S ? SWINGS_RELEASE_S : SKIM_FLING_S) - since_s;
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

/* 0: the table alone */
static float recorded_share(const SkimPose *pose, const HeroWalk *walk) {
    return walk ? shape_smooth(0, 1, pose->recorded) : 0;
}

void skim_pose_stance(const SkimPose *pose, const HeroWalk *walk, HeroStance *stance) {
    const Glide *at = pose->channel;
    const float share = recorded_share(pose, walk);
    const WalkMoment real = share > 0 ? hero_throw_at(walk, pose->clip_s) : (WalkMoment){ 0 };
    stance->pelvis_rad += lerpf(at[SKIM_PELVIS].at, real.pelvis_yaw, share);
    stance->chest_rad += lerpf(at[SKIM_CHEST].at, real.chest_yaw, share);
    stance->lean += at[SKIM_LEAN].at;
    stance->sink_m += at[SKIM_SINK].at;
    stance->split_m += at[SKIM_SPLIT].at;
    stance->steady = fmaxf(stance->steady, clampf(at[SKIM_LEFT_ARM].at, 0, 1));
}

void skim_pose_arms(const SkimPose *pose, const HeroWalk *walk, Skeleton *body, Vec3 stone) {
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
    for (int32_t side = 0; side < SIDE_COUNT && recorded_share(pose, walk) > 0; side++) {
        swing_arm(pose, walk, body, side);
    }
    if (right.weight > 0) {
        const Vec3 fingers = vec3_sub(body->joint[joint_of(JOINT_HAND, SIDE_RIGHT)],
                                      body->joint[joint_of(JOINT_WRIST, SIDE_RIGHT)]);
        body->hand[SIDE_RIGHT] =
            (HandShape){ palm_of(body, vec3_norm(fingers), at[SKIM_PALM].at), HOLDS_CUPPED,
                         clampf(right.weight, 0, 1), 0 };
    }
}

/* against her chest as recorded, the arm that throws a little lower */
static void swing_arm(const SkimPose *pose, const HeroWalk *walk, Skeleton *body, int32_t side) {
    const WalkMoment real = hero_throw_at(walk, pose->clip_s);
    const float lower = side == SIDE_RIGHT ? 1 : 0;
    const Vec3 upper = arm_way(body, real.upper[side], lower * ELBOW_LOWER);
    const Vec3 fore = arm_way(body, real.fore[side], lower * HAND_LOWER);
    const WalkMoment before = hero_throw_at(walk, pose->clip_s - WRIST_LAGS_S);
    const Vec3 elbow = vec3_scale(upper, UPPER_ARM_M), on = vec3_scale(fore, FOREARM_M);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, side)];
    skeleton_reach(body, side,
                   &(ArmGoal){ .wrist = vec3_add(shoulder, vec3_add(elbow, on)),
                               .fingers = arm_way(body, before.fore[side], lower * HAND_LOWER),
                               .pole = upper,
                               .share = recorded_share(pose, walk) });
}

static Vec3 arm_way(const Skeleton *body, Vec3 way, float lower) {
    way.z -= lower;
    return vec3_norm(body_axes_vector(&body->chest, way));
}

/* The thumb is up, ahead on a hand that hangs, and the palm to her left; then turned up by up_rad.
 */
static Vec3 palm_of(const Skeleton *body, Vec3 fingers, float up_rad) {
    const Vec3 thumb = vec3_add((Vec3){ 0, 0, 1 }, vec3_scale(body->chest.fwd, 0.6f));
    const Vec3 left = vec3_norm(vec3_cross(thumb, fingers));
    return vec3_add(vec3_scale(left, cosf(up_rad)),
                    vec3_scale(vec3_cross(fingers, left), sinf(up_rad)));
}

Vec3 skim_pose_hand(const Skeleton *body, float alpha) {
    return vec3_lerp(skeleton_joint_at(body, joint_of(JOINT_WRIST, SIDE_RIGHT), alpha),
                     skeleton_joint_at(body, joint_of(JOINT_HAND, SIDE_RIGHT), alpha), HOLDS_AT);
}

uint32_t skim_pose_hash(const SkimPose *pose) {
    const float recorded[] = { pose->clip_s, pose->recorded };
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, pose->channel, sizeof pose->channel),
                       recorded, sizeof recorded);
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
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, side)];
    const float level = cosf(way.raised), hand = way.around + way.wrist;
    const Vec3 arm = body_axes_vector(
        &axes, (Vec3){ level * cosf(way.around), level * sinf(way.around), sinf(way.raised) });
    const Vec3 fingers =
        body_axes_vector(&axes, (Vec3){ level * cosf(hand), level * sinf(hand), sinf(way.raised) });
    const float reach_m = clampf(way.reach_m, ARM_FOLDED_M, ARM_MOST_M);
    /* her elbow hangs, and stays behind the hand that swings */
    const Vec3 hangs = body_axes_vector(&axes, (Vec3){ -0.55f, 0.25f * side_sign(side), -0.80f });
    const Vec3 wrist = vec3_add(shoulder, vec3_scale(arm, reach_m));
    skeleton_reach(body, side,
                   &(ArmGoal){
                       .wrist = wrist, .fingers = fingers, .pole = hangs, .share = weight });
}
