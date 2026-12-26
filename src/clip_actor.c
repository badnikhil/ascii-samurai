#include "clip_actor.h"

#include "clip_parts.h"
#include "hero_shape.h"
#include "stance.h"

#define REACHES 0.995f /* a limb is never quite straight */
#define REACH_ROUNDS 6
#define STANDS_UNDER_M 0.03f
#define SINKS_MOST_M 0.15f

typedef struct {
    Vec3 ankle, ball, toe, along; /* along: over the ground, unit */
    bool stands;
} Foot;

static ClipFrame laid_out(const ClipPlay *play, float leg_m);
static void blend(ClipFrame *from, const ClipFrame *to, float share);
static float heading_of(const ClipFrame *frame);
static Vec2 hips_of(const ClipFrame *frame);
static void pose_trunk(const ClipFrame *seen, const BodyBuild *build, Skeleton *body);
static Foot foot_of(const ClipFrame *seen, const BodyBuild *build, float ground_m, int32_t side);
static float hips_too_high_m(const Foot *foot, Vec3 hip, float most_m);
static void pose_leg(const ClipFrame *seen, const BodyBuild *build, const Foot *foot,
                     Skeleton *body, int32_t side);
static KatanaPose sword_of(const ClipActor *actor, const ClipFrame *seen, const Skeleton *body);
static void pose_arm(const ClipActor *actor, const ClipFrame *seen, const KatanaPose *sword,
                     Skeleton *body, int32_t side);
static Vec3 fist_wanted(const ClipActor *actor, const ClipFrame *seen, const Skeleton *body,
                        int32_t side);

static float leg_m_of(const BodyBuild *build) {
    return build->thigh_m + build->shank_m;
}

void clip_actor_begin(ClipActor *actor, const BodyBuild *build, const Clip *clip, float from_s,
                      Vec2 at, float heading_rad) {
    *actor = (ClipActor){ .build = build, .now = { .clip = clip, .time_s = from_s, .at = at } };
    ClipFrame frame;
    clip_sample(clip, from_s, &frame);
    actor->now.from = hips_of(&frame);
    actor->now.turn_rad = heading_rad - heading_of(&frame);
}

void clip_actor_go_on(ClipActor *actor, const Clip *clip, float from_s, float fades_s) {
    const ClipFrame here = laid_out(&actor->now, leg_m_of(actor->build));
    const ClipPlay was = actor->now;
    clip_actor_begin(actor, actor->build, clip, from_s, hips_of(&here), heading_of(&here));
    actor->was = was;
    actor->fades_s = fades_s;
}

void clip_actor_step(ClipActor *actor, float dt_s) {
    actor->now.time_s += dt_s;
    actor->was.time_s += dt_s;
    actor->faded_s += fabsf(dt_s);
}

float clip_actor_heading(const ClipActor *actor) {
    const ClipFrame seen = laid_out(&actor->now, leg_m_of(actor->build));
    return heading_of(&seen);
}

void clip_actor_pose(const ClipActor *actor, const Terrain *terrain, Skeleton *body,
                     KatanaPose *sword) {
    const BodyBuild *build = actor->build;
    ClipFrame seen = laid_out(&actor->now, leg_m_of(build));
    if (actor->faded_s < actor->fades_s) {
        const ClipFrame was = laid_out(&actor->was, leg_m_of(build));
        blend(&seen, &was, 1 - shape_smooth(0, actor->fades_s, actor->faded_s));
    }
    Foot foot[SIDE_COUNT];
    float under_m = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 toe = seen.at[CLIP_TOE + side];
        const float ground_m = terrain_height(terrain, toe.x, toe.y);
        foot[side] = foot_of(&seen, build, ground_m, side);
        under_m += 0.5f * ground_m;
    }
    for (int32_t point = 0; point < CLIP_POINTS; point++) {
        seen.at[point].z += under_m + build->ankle_m;
    }
    pose_trunk(&seen, build, body);
    float sinks_m = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        sinks_m = fmaxf(sinks_m, hips_too_high_m(&foot[side], body->joint[JOINT_HIP + side],
                                                 REACHES * leg_m_of(build)));
    }
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        body->joint[i].z -= sinks_m;
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        pose_leg(&seen, build, &foot[side], body, side);
    }
    *sword = sword_of(actor, &seen, body);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        pose_arm(actor, &seen, sword, body, side);
    }
}

static ClipFrame laid_out(const ClipPlay *play, float leg_m) {
    ClipFrame out;
    clip_sample(play->clip, play->time_s, &out);
    const float c = cosf(play->turn_rad), s = sinf(play->turn_rad);
    for (int32_t i = 0; i < CLIP_POINTS; i++) {
        const Vec3 at = vec3_scale(out.at[i], leg_m);
        const float x = at.x - play->from.x * leg_m, y = at.y - play->from.y * leg_m;
        out.at[i] = (Vec3){ play->at.x + c * x - s * y, play->at.y + s * x + c * y, at.z };
    }
    Vec3 *const ways[] = { &out.head_left, &out.head_up, &out.blade, &out.edge };
    for (int32_t i = 0; i < 4; i++) {
        const Vec3 way = *ways[i];
        *ways[i] = (Vec3){ c * way.x - s * way.y, s * way.x + c * way.y, way.z };
    }
    return out;
}

static void blend(ClipFrame *from, const ClipFrame *to, float share) {
    for (int32_t i = 0; i < CLIP_POINTS; i++) {
        from->at[i] = vec3_lerp(from->at[i], to->at[i], share);
    }
    from->head_left = vec3_norm(vec3_lerp(from->head_left, to->head_left, share));
    from->head_up = clip_square_to(vec3_lerp(from->head_up, to->head_up, share), from->head_left);
    from->blade = vec3_norm(vec3_lerp(from->blade, to->blade, share));
    from->edge = clip_square_to(vec3_lerp(from->edge, to->edge, share), from->blade);
    from->left_holds = lerpf(from->left_holds, to->left_holds, share);
}

static Vec2 hips_of(const ClipFrame *frame) {
    const Vec3 at = vec3_lerp(frame->at[CLIP_HIP], frame->at[CLIP_HIP + 1], 0.5f);
    return (Vec2){ at.x, at.y };
}

static float heading_of(const ClipFrame *frame) {
    const Vec3 left = vec3_sub(frame->at[CLIP_HIP + SIDE_LEFT], frame->at[CLIP_HIP + SIDE_RIGHT]);
    return atan2f(-left.x, left.y);
}

static void pose_trunk(const ClipFrame *seen, const BodyBuild *build, Skeleton *body) {
    const Vec3 *at = seen->at;
    const Vec3 hips = vec3_lerp(at[CLIP_HIP], at[CLIP_HIP + 1], 0.5f);
    const Vec3 loin = vec3_norm(vec3_sub(at[CLIP_WAIST], hips));
    body->pelvis = body_axes_from(vec3_sub(at[CLIP_HIP], at[CLIP_HIP + 1]), loin);
    body->chest = body_axes_from(vec3_sub(at[CLIP_SHOULDER], at[CLIP_SHOULDER + 1]),
                                 vec3_sub(at[CLIP_NECK], at[CLIP_WAIST]));
    body->head = body_axes_from(seen->head_left, seen->head_up);
    Vec3 *joint = body->joint;
    joint[JOINT_PELVIS] = hips;
    joint[JOINT_WAIST] = vec3_add(hips, vec3_scale(loin, build->to_waist_m));
    joint[JOINT_NECK] = vec3_add(joint[JOINT_WAIST], vec3_scale(body->chest.up, build->to_neck_m));
    joint[JOINT_HEAD] = vec3_add(joint[JOINT_NECK], vec3_scale(body->head.up, build->to_head_m));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float out = side_sign(side);
        joint[JOINT_HIP + side] =
            vec3_add(hips, vec3_scale(body->pelvis.left, out * build->half_hips_m));
        joint[JOINT_SHOULDER + side] =
            vec3_add(joint[JOINT_NECK],
                     body_axes_vector(&body->chest, (Vec3){ 0, out * build->half_shoulders_m,
                                                            build->shoulder_over_neck_m }));
    }
}

/* The ball of the foot is where the clip has the toe joint: if that stands still, so does he. The
 * sole turns about it when the heel goes up. */
static Foot foot_of(const ClipFrame *seen, const BodyBuild *build, float ground_m, int32_t side) {
    const Vec3 ankle = seen->at[CLIP_ANKLE + side], toe = seen->at[CLIP_TOE + side];
    const Vec3 along = vec3_norm((Vec3){ toe.x - ankle.x, toe.y - ankle.y, 0 });
    /* both heights are 0 when it stands flat */
    const float sine = clampf((toe.z - ankle.z) / build->ball_ahead_m, -0.95f, 0.6f);
    const float cosine = sqrtf(1 - sine * sine);
    const Vec3 sole = vec3_add(vec3_scale(along, cosine), (Vec3){ 0, 0, sine });
    const Vec3 up = vec3_add(vec3_scale(along, -sine), (Vec3){ 0, 0, cosine });
    Foot foot = { .ball = { toe.x, toe.y, ground_m + fmaxf(toe.z, 0) }, .along = along };
    const Vec3 under = vec3_sub(foot.ball, vec3_scale(sole, build->ball_ahead_m));
    foot.ankle = vec3_add(under, vec3_scale(up, build->ankle_m));
    foot.toe = vec3_add(foot.ball, vec3_scale(sole, build->toe_ahead_m - build->ball_ahead_m));
    foot.toe.z = fmaxf(foot.toe.z, ground_m); /* toes bend */
    foot.stands = toe.z < STANDS_UNDER_M;
    return foot;
}

/* so far the hips must come down or the leg does not reach a foot that stands */
static float hips_too_high_m(const Foot *foot, Vec3 hip, float most_m) {
    const float x = foot->ankle.x - hip.x, y = foot->ankle.y - hip.y;
    const float down_m = sqrtf(fmaxf(most_m * most_m - x * x - y * y, 0));
    return foot->stands ? clampf(hip.z - foot->ankle.z - down_m, 0, SINKS_MOST_M) : 0;
}

static void pose_leg(const ClipFrame *seen, const BodyBuild *build, const Foot *foot,
                     Skeleton *body, int32_t side) {
    Vec3 *joint = body->joint;
    const Vec3 hip = joint[JOINT_HIP + side], leg = vec3_sub(foot->ankle, hip);
    const float most_m = REACHES * leg_m_of(build), far_m = vec3_len(leg);
    const Vec3 back = vec3_scale(leg, fmaxf(far_m - most_m, 0) / fmaxf(far_m, 1e-6f));
    const Vec3 ankle = vec3_sub(foot->ankle, back);
    const Vec3 pole =
        vec3_sub(seen->at[CLIP_KNEE + side],
                 vec3_lerp(seen->at[CLIP_HIP + side], seen->at[CLIP_ANKLE + side], 0.5f));
    /* a leg almost straight hardly says which way it bends: then over the toes */
    joint[JOINT_KNEE + side] =
        limb_middle_joint(hip, ankle, (LimbLengths){ build->thigh_m, build->shank_m },
                          vec3_add(pole, vec3_scale(foot->along, 0.03f)));
    joint[JOINT_ANKLE + side] = ankle;
    joint[JOINT_BALL + side] = vec3_sub(foot->ball, back);
    joint[JOINT_TOE + side] = vec3_sub(foot->toe, back);
}

/* The right fist goes where the clip has it from his own shoulder; the sword comes nearer if an arm
 * would be too short for it. */
static KatanaPose sword_of(const ClipActor *actor, const ClipFrame *seen, const Skeleton *body) {
    const BodyBuild *build = actor->build;
    const Vec3 left = vec3_cross(seen->edge, seen->blade);
    KatanaPose sword = { fist_wanted(actor, seen, body, SIDE_RIGHT),
                         body_axes_from(left, seen->edge) };
    sword.guard = vec3_add(sword.guard, vec3_scale(sword.axes.fwd, STANCE_RIGHT_GRIP_M));
    const float most_m = REACHES * (build->upper_arm_m + build->forearm_m + 0.5f * build->hand_m);
    static const float BACK_M[SIDE_COUNT] = { STANCE_LEFT_GRIP_M, STANCE_RIGHT_GRIP_M };
    for (int32_t round = 0; round < REACH_ROUNDS * SIDE_COUNT; round++) {
        const int32_t side = round % SIDE_COUNT;
        const float holds = side == SIDE_LEFT ? seen->left_holds : 1;
        const Vec3 fist = vec3_sub(sword.guard, vec3_scale(sword.axes.fwd, BACK_M[side]));
        const Vec3 arm = vec3_sub(fist, body->joint[JOINT_SHOULDER + side]);
        const float over_m = fmaxf(vec3_len(arm) - most_m, 0) * holds;
        sword.guard = vec3_sub(sword.guard, vec3_scale(vec3_norm(arm), over_m));
    }
    return sword;
}

/* A fist goes on from the forearm; the elbow bends to the side it does in the clip. */
static void pose_arm(const ClipActor *actor, const ClipFrame *seen, const KatanaPose *sword,
                     Skeleton *body, int32_t side) {
    const BodyBuild *build = actor->build;
    const float palm_m = 0.5f * build->hand_m;
    const Vec3 shoulder = body->joint[JOINT_SHOULDER + side];
    const float back_m = side == SIDE_LEFT ? STANCE_LEFT_GRIP_M : STANCE_RIGHT_GRIP_M;
    Vec3 fist = vec3_sub(sword->guard, vec3_scale(sword->axes.fwd, back_m));
    if (side == SIDE_LEFT && seen->left_holds < 1) {
        fist = vec3_lerp(fist_wanted(actor, seen, body, side), fist, seen->left_holds);
    }
    const Vec3 *at = seen->at;
    const Vec3 bends = vec3_sub(at[CLIP_ELBOW + side],
                                vec3_lerp(at[CLIP_SHOULDER + side], at[CLIP_WRIST + side], 0.5f));
    const Vec3 hangs =
        body_axes_vector(&body->chest, (Vec3){ -0.01f, 0.02f * side_sign(side), -0.04f });
    const Vec3 elbow = limb_middle_joint(
        shoulder, fist, (LimbLengths){ build->upper_arm_m, build->forearm_m + palm_m },
        vec3_add(bends, hangs));
    const Vec3 way = vec3_norm(vec3_sub(fist, elbow));
    body->joint[JOINT_ELBOW + side] = elbow;
    body->joint[JOINT_WRIST + side] = vec3_add(elbow, vec3_scale(way, build->forearm_m));
    body->joint[JOINT_HAND + side] =
        vec3_add(body->joint[JOINT_WRIST + side], vec3_scale(way, build->hand_m));
}

/* from his own shoulder, by the length of his arm against that in the clip */
static Vec3 fist_wanted(const ClipActor *actor, const ClipFrame *seen, const Skeleton *body,
                        int32_t side) {
    const BodyBuild *build = actor->build;
    const float arm_m = build->upper_arm_m + build->forearm_m;
    const float times = arm_m / (actor->now.clip->arm * leg_m_of(build));
    const Vec3 *at = seen->at;
    const Vec3 way = vec3_sub(at[CLIP_WRIST + side], at[CLIP_SHOULDER + side]);
    const Vec3 forearm = vec3_norm(vec3_sub(at[CLIP_WRIST + side], at[CLIP_ELBOW + side]));
    return vec3_add(body->joint[JOINT_SHOULDER + side],
                    vec3_add(vec3_scale(way, times), vec3_scale(forearm, 0.5f * build->hand_m)));
}
