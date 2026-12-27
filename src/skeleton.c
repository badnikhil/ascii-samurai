#include "skeleton.h"

#include <string.h>

#include "hero_shape.h"
#include "rotation.h"

#define ARM_REACH_M (0.995f * (UPPER_ARM_M + FOREARM_M))
#define SHOULDER_GIVES_M 0.04f /* TASTE: the blade and the collarbone go along */
#define BENDS_BEFORE_M 0.03f   /* she bends down before her arm is quite straight */
#define BENDS_MOST_RAD 0.9f
#define BEND_ROUNDS 4
/* her hips and an arm in its sleeve together: half their breadth and depth, how far up and down */
#define HIPS_HALF_WIDE_M 0.215f
#define HIPS_HALF_DEEP_M 0.165f
#define HIPS_UP_M 0.20f
#define HIPS_DOWN_M -0.25f
#define HIPS_FADE_M 0.10f
#define ELBOW_ROUNDS 8
#define ELBOW_TURNS 1.5f /* of what is missing in a round */

typedef struct {
    Joint from, to;
    float mass; /* fraction of the body */
    float com;  /* where its centre lies, as a part of the way from `from` to `to` */
} Segment;

/* Winter, table 4.1 (after Dempster), limbs once per side. The trunk's row runs from the hips to
 * the shoulders with its centre halfway; JOINT_NECK lies at that upper end. */
static const Segment TRUNK_AND_HEAD[] = {
    { JOINT_PELVIS, JOINT_NECK, 0.497f, 0.50f },
    { JOINT_NECK, JOINT_HEAD, 0.081f, 1.0f },
};
static const Segment LIMBS[] = {
    { JOINT_SHOULDER, JOINT_ELBOW, 0.028f, 0.436f }, { JOINT_ELBOW, JOINT_WRIST, 0.016f, 0.430f },
    { JOINT_WRIST, JOINT_HAND, 0.006f, 0.506f },     { JOINT_HIP, JOINT_KNEE, 0.100f, 0.433f },
    { JOINT_KNEE, JOINT_ANKLE, 0.0465f, 0.433f },    { JOINT_ANKLE, JOINT_BALL, 0.0145f, 0.50f },
};
enum {
    TRUNK_SEGMENTS = sizeof TRUNK_AND_HEAD / sizeof TRUNK_AND_HEAD[0],
    LIMB_SEGMENTS = sizeof LIMBS / sizeof LIMBS[0]
};

static Vec3 segment_moment(const Skeleton *s, Segment segment, int32_t side);
static void bend_to(Skeleton *body, int32_t side, Vec3 wrist, float share);
static void bend_trunk(Skeleton *body, Vec3 turn);
static Vec3 out_of_hips(const Skeleton *body, Vec3 at);

const BodyBuild HER_BUILD = {
    .hip_m = HIP_HEIGHT_M,
    .ankle_m = ANKLE_HEIGHT_M,
    .thigh_m = THIGH_M,
    .shank_m = SHANK_M,
    .upper_arm_m = UPPER_ARM_M,
    .forearm_m = FOREARM_M,
    .hand_m = HAND_M,
    .half_hips_m = HALF_HIPS_M,
    .half_shoulders_m = HALF_SHOULDERS_M,
    .heel_back_m = HEEL_BACK_M,
    .ball_ahead_m = BALL_AHEAD_M,
    .toe_ahead_m = TOE_AHEAD_M,
    .to_waist_m = WAIST_TO_PELVIS_M,
    .to_neck_m = WAIST_TO_NECK_M,
    .to_head_m = NECK_TO_HEAD_M,
    .shoulder_over_neck_m = SHOULDER_HEIGHT_M - HIP_HEIGHT_M - WAIST_TO_PELVIS_M - WAIST_TO_NECK_M,
    .step = 1,
};

BodyBuild body_build_scaled(const BodyBuild *build, float times) {
    BodyBuild out = *build;
    float *const lengths[] = { &out.hip_m,
                               &out.ankle_m,
                               &out.thigh_m,
                               &out.shank_m,
                               &out.upper_arm_m,
                               &out.forearm_m,
                               &out.hand_m,
                               &out.half_hips_m,
                               &out.half_shoulders_m,
                               &out.heel_back_m,
                               &out.ball_ahead_m,
                               &out.toe_ahead_m,
                               &out.to_waist_m,
                               &out.to_neck_m,
                               &out.to_head_m,
                               &out.shoulder_over_neck_m };
    for (size_t i = 0; i < sizeof lengths / sizeof lengths[0]; i++) {
        *lengths[i] *= times;
    }
    return out;
}

void skeleton_begin_step(Skeleton *s) {
    memcpy(s->prev, s->joint, sizeof s->prev);
    memcpy(s->hand_prev, s->hand, sizeof s->hand_prev);
    s->head_prev = s->head;
}

BodyAxes skeleton_head_at(const Skeleton *s, float alpha) {
    return body_axes_from(vec3_lerp(s->head_prev.left, s->head.left, alpha),
                          vec3_lerp(s->head_prev.up, s->head.up, alpha));
}

BodyAxes body_axes_from(Vec3 to_left, Vec3 up) {
    const Vec3 left = vec3_norm(to_left);
    const Vec3 fwd = vec3_norm(vec3_cross(left, up));
    return (BodyAxes){ fwd, left, vec3_cross(fwd, left) };
}

BodyAxes body_axes(Vec3 up, float heading_rad, float roll_rad) {
    Vec3 spine = vec3_norm(up);
    Vec3 facing = { cosf(heading_rad), sinf(heading_rad), 0 };
    Vec3 fwd = vec3_norm(vec3_sub(facing, vec3_scale(spine, vec3_dot(facing, spine))));
    Vec3 left = vec3_cross(spine, fwd);
    float c = cosf(roll_rad), s = sinf(roll_rad);
    return (BodyAxes){ .fwd = fwd,
                       .left = vec3_add(vec3_scale(left, c), vec3_scale(spine, s)),
                       .up = vec3_sub(vec3_scale(spine, c), vec3_scale(left, s)) };
}

/* the triangle of the two bones and the line from root to end, by the law of cosines */
Vec3 limb_middle_joint(Vec3 root, Vec3 end, LimbLengths bones, Vec3 pole) {
    Vec3 line = vec3_sub(end, root);
    float reach_m = vec3_len(line);
    Vec3 along = vec3_norm(line);
    float longest_m = bones.upper_m + bones.lower_m;
    float shortest_m = fabsf(bones.upper_m - bones.lower_m);
    float span_m = fmaxf(clampf(reach_m, shortest_m, longest_m), 1e-6f);
    float along_m =
        (span_m * span_m + bones.upper_m * bones.upper_m - bones.lower_m * bones.lower_m) /
        (2 * span_m);
    float aside_m = sqrtf(fmaxf(bones.upper_m * bones.upper_m - along_m * along_m, 0));
    Vec3 aside = vec3_norm(vec3_sub(pole, vec3_scale(along, vec3_dot(pole, along))));
    return vec3_add(root, vec3_add(vec3_scale(along, along_m), vec3_scale(aside, aside_m)));
}

void skeleton_come_from(Skeleton *body, const Skeleton *from, float share) {
    Vec3 *joint = body->joint;
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        joint[i] = vec3_lerp(from->joint[i], joint[i], share);
    }
    static const Joint ROOT[2] = { JOINT_HIP, JOINT_SHOULDER };
    static const LimbLengths BONES[2] = { { THIGH_M, SHANK_M }, { UPPER_ARM_M, FOREARM_M } };
    for (int32_t i = 0; i < 2 * SIDE_COUNT; i++) { /* a limb: its three joints lie in pairs */
        Vec3 *root = &joint[ROOT[i / 2] + i % 2], *middle = root + SIDE_COUNT;
        *middle = limb_middle_joint(*root, middle[SIDE_COUNT], BONES[i / 2],
                                    vec3_sub(*middle, *root));
    }
    BodyAxes *now[] = { &body->pelvis, &body->chest, &body->head };
    const BodyAxes *was[] = { &from->pelvis, &from->chest, &from->head };
    for (int32_t i = 0; i < 3; i++) {
        *now[i] = body_axes_from(vec3_lerp(was[i]->left, now[i]->left, share),
                                 vec3_lerp(was[i]->up, now[i]->up, share));
    }
}

/* so far that her arm is long enough */
static void bend_to(Skeleton *body, int32_t side, Vec3 wrist, float share) {
    const Joint shoulder = joint_of(JOINT_SHOULDER, side);
    Skeleton bent = *body;
    Vec3 turn = { 0, 0, 0 };
    for (int32_t i = 0; i < BEND_ROUNDS; i++) {
        const Vec3 arm = vec3_sub(wrist, bent.joint[shoulder]);
        const float short_m = vec3_len(arm) - (ARM_REACH_M - BENDS_BEFORE_M);
        if (short_m <= 0) {
            break;
        }
        const Vec3 trunk = vec3_sub(bent.joint[shoulder], bent.joint[JOINT_PELVIS]);
        const Vec3 axis = vec3_cross(trunk, vec3_norm(arm)); /* as long as the shoulder gains */
        const float gains_m = fmaxf(vec3_len(axis), 0.1f);
        turn = vec3_add(turn, vec3_scale(axis, short_m / (gains_m * gains_m)));
        turn = vec3_scale(turn, fminf(1, BENDS_MOST_RAD / fmaxf(vec3_len(turn), 1e-6f)));
        bent = *body;
        bend_trunk(&bent, turn);
    }
    bend_trunk(body, vec3_scale(turn, share));
}

/* all above the hips; the small of her back halfway, and her head stays more upright */
static void bend_trunk(Skeleton *body, Vec3 turn) {
    const Vec3 hips = body->joint[JOINT_PELVIS];
    const Vec3 half = vec3_scale(turn, 0.5f);
    for (int32_t i = JOINT_WAIST; i < JOINT_HIP; i++) {
        const Vec3 way = vec3_sub(body->joint[i], hips);
        body->joint[i] = vec3_add(hips, rotation_apply(i == JOINT_WAIST ? half : turn, way));
    }
    BodyAxes *parts[] = { &body->chest, &body->head };
    const Vec3 turns[] = { turn, half };
    for (int32_t i = 0; i < 2; i++) {
        *parts[i] = body_axes_from(rotation_apply(turns[i], parts[i]->left),
                                   rotation_apply(turns[i], parts[i]->up));
    }
}

void skeleton_arms_off_hips(Skeleton *body) {
    for (int32_t i = 0; i < ELBOW_ROUNDS * SIDE_COUNT; i++) {
        const int32_t side = i % SIDE_COUNT;
        const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, side)];
        const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, side)];
        Vec3 *elbow = &body->joint[joint_of(JOINT_ELBOW, side)];
        const Vec3 out = vec3_add(out_of_hips(body, *elbow),
                                  out_of_hips(body, vec3_lerp(*elbow, wrist, 0.5f)));
        if (vec3_dot(out, out) > 0) {
            const Vec3 there = vec3_add(*elbow, vec3_scale(out, ELBOW_TURNS));
            *elbow = limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M },
                                       vec3_sub(there, shoulder));
        }
    }
}

/* the way out for a point that is in them */
static Vec3 out_of_hips(const Skeleton *body, Vec3 at) {
    const BodyAxes *hips = &body->pelvis;
    const Vec3 way = vec3_sub(at, body->joint[JOINT_PELVIS]);
    const float up_m = vec3_dot(way, hips->up);
    const float x = vec3_dot(way, hips->fwd), y = vec3_dot(way, hips->left);
    const float share = hypotf(x / HIPS_HALF_DEEP_M, y / HIPS_HALF_WIDE_M);
    const float more = fminf(fmaxf(1 / fmaxf(share, 0.2f) - 1, 0), 2) *
                       shape_smooth(HIPS_UP_M + HIPS_FADE_M, HIPS_UP_M, up_m) *
                       shape_smooth(HIPS_DOWN_M - HIPS_FADE_M, HIPS_DOWN_M, up_m);
    return body_axes_vector(hips, (Vec3){ x * more, y * more, 0 });
}

float grasp_hand(const Grasp *grasp, float now) {
    return shape_smooth(grasp->sets_out, grasp->holds, now) *
           (1 - shape_smooth(grasp->lets_go, grasp->has_left, now));
}

float grasp_carried(const Grasp *grasp, float now) {
    return shape_smooth(grasp->holds, grasp->lets_go, now);
}

Vec3 skeleton_reach(Skeleton *body, int32_t side, const ArmGoal *goal) {
    Vec3 *shoulder = &body->joint[joint_of(JOINT_SHOULDER, side)];
    Vec3 *elbow = &body->joint[joint_of(JOINT_ELBOW, side)];
    Vec3 *wrist = &body->joint[joint_of(JOINT_WRIST, side)];
    Vec3 *hand = &body->joint[joint_of(JOINT_HAND, side)];
    const float share = clampf(goal->share, 0, 1), first = share * (2 - share);
    bend_to(body, side, goal->wrist, goal->trunk_stays ? 0 : share);
    const Vec3 was = vec3_sub(*wrist, *shoulder), to = vec3_sub(goal->wrist, *shoulder);
    const Vec3 bent = vec3_norm(vec3_sub(*elbow, *shoulder));
    const Vec3 points = vec3_norm(vec3_sub(*hand, *wrist));
    const Vec3 fingers = vec3_lerp(points, goal->fingers, share * share);
    const float stretched = clampf(2 * vec3_len(to) / ARM_REACH_M - 1, 0, 1);
    const Vec3 gives = vec3_scale(vec3_norm(to), SHOULDER_GIVES_M * stretched * first);
    const Vec3 there = vec3_sub(to, gives);
    const Vec3 way = vec3_norm(vec3_lerp(vec3_norm(was), vec3_norm(there), share));
    const float far_m = fminf(lerpf(vec3_len(was), vec3_len(there), share), ARM_REACH_M);
    *shoulder = vec3_add(*shoulder, gives);
    *wrist = vec3_add(*shoulder, vec3_scale(way, far_m));
    *elbow = limb_middle_joint(*shoulder, *wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M },
                               vec3_lerp(bent, vec3_norm(goal->pole), first));
    *hand = vec3_add(*wrist, vec3_scale(vec3_norm(fingers), HAND_M));
    if (vec3_dot(goal->palm, goal->palm) > 0) {
        body->hand[side] = (HandShape){ goal->palm, goal->cups, share };
    }
    return vec3_sub(*wrist, goal->wrist);
}

Vec3 skeleton_com(const Skeleton *s) {
    Vec3 sum = { 0 };
    for (int32_t i = 0; i < TRUNK_SEGMENTS; i++) {
        sum = vec3_add(sum, segment_moment(s, TRUNK_AND_HEAD[i], SIDE_LEFT));
    }
    for (int32_t i = 0; i < LIMB_SEGMENTS; i++) {
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            sum = vec3_add(sum, segment_moment(s, LIMBS[i], side));
        }
    }
    return sum; /* the masses add up to 1 */
}

static Vec3 segment_moment(const Skeleton *s, Segment segment, int32_t side) {
    Vec3 from = s->joint[joint_of(segment.from, side)], to = s->joint[joint_of(segment.to, side)];
    return vec3_scale(vec3_lerp(from, to, segment.com), segment.mass);
}
