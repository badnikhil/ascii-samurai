#include "stance.h"

#define PELVIS_LEAN_SHARE 0.5f
#define REACHES 0.998f /* a limb is never quite straight */
#define HEEL_MOST_M 0.15f
#define HEEL_STEPS 12

static void pose_trunk(const Stance *stance, const BodyBuild *build, Skeleton *body);
static float pose_leg(const Stance *stance, const BodyBuild *build, Skeleton *body, int32_t side);
static float pose_arm(const Stance *stance, const BodyBuild *build, Skeleton *body, int32_t side);
static Vec3 foot_point(const StanceFoot *foot, const BodyBuild *build, float heel_m, float ahead_m,
                       float up_m);

float stance_pose(const Stance *stance, const BodyBuild *build, Skeleton *body) {
    float lacks_m = 0;
    pose_trunk(stance, build, body);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (!stance->on_heels) {
            lacks_m = fmaxf(lacks_m, pose_leg(stance, build, body, side));
        }
        lacks_m = fmaxf(lacks_m, pose_arm(stance, build, body, side));
    }
    return lacks_m;
}

static void pose_trunk(const Stance *stance, const BodyBuild *build, Skeleton *body) {
    const Vec2 lean = stance->lean;
    body->pelvis = body_axes((Vec3){ PELVIS_LEAN_SHARE * lean.x, PELVIS_LEAN_SHARE * lean.y, 1 },
                             stance->pelvis_rad, 0);
    body->chest = body_axes((Vec3){ lean.x, lean.y, 1 }, stance->chest_rad, 0);
    const float c = cosf(stance->head_rad), s = sinf(stance->head_rad);
    body->head = body_axes(
        (Vec3){ c * stance->bow - s * stance->tilt, s * stance->bow + c * stance->tilt, 1 },
        stance->head_rad, 0);
    Vec3 *joint = body->joint;
    joint[JOINT_PELVIS] = stance->hips;
    const Vec3 loin = vec3_norm(vec3_add(body->pelvis.up, body->chest.up));
    joint[JOINT_WAIST] = vec3_add(stance->hips, vec3_scale(loin, build->to_waist_m));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(body->chest.up, build->to_neck_m));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, build->to_head_m));
}

/* The hips are where they are: a leg too short for that goes up on the ball of its foot. */
static float pose_leg(const Stance *stance, const BodyBuild *build, Skeleton *body, int32_t side) {
    const StanceFoot *foot = &stance->foot[side];
    const float out = side_sign(side), most_m = REACHES * (build->thigh_m + build->shank_m);
    const Vec3 hip =
        vec3_add(stance->hips, vec3_scale(body->pelvis.left, out * build->half_hips_m));
    float heel_m = foot->heel_m;
    Vec3 ankle = foot_point(foot, build, heel_m, 0, build->ankle_m);
    for (int32_t i = 0; i < HEEL_STEPS && vec3_len(vec3_sub(ankle, hip)) > most_m; i++) {
        heel_m = fminf(heel_m + HEEL_MOST_M / HEEL_STEPS, HEEL_MOST_M);
        ankle = foot_point(foot, build, heel_m, 0, build->ankle_m);
    }
    const float c = cosf(foot->yaw_rad), s = sinf(foot->yaw_rad);
    /* the knee goes over the toes */
    const Vec3 pole = vec3_add((Vec3){ c, s, 0.1f }, vec3_scale(body->pelvis.left, 0.12f * out));
    body->joint[joint_of(JOINT_HIP, side)] = hip;
    body->joint[joint_of(JOINT_KNEE, side)] =
        limb_middle_joint(hip, ankle, (LimbLengths){ build->thigh_m, build->shank_m }, pole);
    body->joint[joint_of(JOINT_ANKLE, side)] = ankle;
    body->joint[joint_of(JOINT_BALL, side)] = foot_point(foot, build, 0, build->ball_ahead_m, 0);
    body->joint[joint_of(JOINT_TOE, side)] = foot_point(foot, build, 0, build->toe_ahead_m, 0);
    return fmaxf(vec3_len(vec3_sub(ankle, hip)) - most_m, 0);
}

/* so far ahead of the ankle and over the sole, the foot turned up about its ball */
static Vec3 foot_point(const StanceFoot *foot, const BodyBuild *build, float heel_m, float ahead_m,
                       float up_m) {
    const float back_m = build->ball_ahead_m - ahead_m;
    const float sine = clampf(heel_m / build->ball_ahead_m, 0, 0.95f);
    const float cosine = sqrtf(1 - sine * sine);
    const float x = build->ball_ahead_m - back_m * cosine + up_m * sine;
    const float z = back_m * sine + up_m * cosine;
    return vec3_add(foot->at, (Vec3){ x * cosf(foot->yaw_rad), x * sinf(foot->yaw_rad), z });
}

/* A fist on a hilt goes on from the forearm; the elbow hangs down and out. */
static float pose_arm(const Stance *stance, const BodyBuild *build, Skeleton *body, int32_t side) {
    const float out = side_sign(side), palm_m = 0.5f * build->hand_m;
    const bool on_other = side == SIDE_LEFT && stance->both;
    const KatanaPose *sword = &stance->sword[on_other ? SIDE_RIGHT : side];
    const Vec3 shoulder =
        vec3_add(body->joint[JOINT_NECK],
                 body_axes_vector(&body->chest, (Vec3){ 0, out * build->half_shoulders_m,
                                                        build->shoulder_over_neck_m }));
    const Vec3 hangs = { -0.15f, 0.50f * out, -1 }, back = { -1, 0.7f * out, 0 };
    const float drawn = side == SIDE_LEFT ? stance->left_back : 0;
    const Vec3 pole = body_axes_vector(&body->chest, vec3_lerp(hangs, back, drawn));
    const float grip = clampf(stance->grip[side], 0, 1);
    /* the free hand */
    const LimbLengths arm = { build->upper_arm_m, build->forearm_m };
    const StanceHand *hand = &stance->hand[side];
    Vec3 wrist = hand->wrist, elbow = limb_middle_joint(shoulder, wrist, arm, pole);
    Vec3 fingers = hand->axes.fwd;
    float lacks_m =
        (1 - grip) *
        fmaxf(vec3_len(vec3_sub(wrist, shoulder)) - REACHES * (arm.upper_m + arm.lower_m), 0);
    if (grip > 0) {
        const float back_m = on_other ? STANCE_LEFT_GRIP_M : STANCE_RIGHT_GRIP_M;
        const Vec3 fist = vec3_sub(sword->guard, vec3_scale(sword->axes.fwd, back_m));
        const LimbLengths to_fist = { arm.upper_m, arm.lower_m + palm_m };
        const Vec3 bends = limb_middle_joint(shoulder, fist, to_fist, pole);
        const Vec3 way = vec3_norm(vec3_sub(fist, bends));
        const Vec3 held = vec3_add(bends, vec3_scale(way, arm.lower_m));
        lacks_m += grip * fmaxf(vec3_len(vec3_sub(fist, shoulder)) -
                                    REACHES * (to_fist.upper_m + to_fist.lower_m),
                                0);
        wrist = vec3_lerp(wrist, held, grip);
        elbow = grip < 1 ? limb_middle_joint(shoulder, wrist, arm, pole) : bends;
        fingers = vec3_norm(vec3_lerp(fingers, way, grip));
    }
    body->joint[joint_of(JOINT_SHOULDER, side)] = shoulder;
    body->joint[joint_of(JOINT_ELBOW, side)] = elbow;
    body->joint[joint_of(JOINT_WRIST, side)] = wrist;
    body->joint[joint_of(JOINT_HAND, side)] = vec3_add(wrist, vec3_scale(fingers, build->hand_m));
    return lacks_m;
}
