#include "archery.h"

#include "arrows.h"
#include "hero_shape.h"

/* All postures by eye, after the eight stages of kyudo: no recorded archer is here. */

/* side on: hips and breast right of the way she faces, which is itself right of the target */
#define HIPS_SIDE_RAD 0.35f
#define CHEST_SIDE_RAD 0.62f
#define FEET_APART_M 0.42f /* the left one towards the target */
#define SINKS_M 0.03f
#define TREMBLES_M 0.0025f /* the string at full draw */

/* her hand on the bow, metres along the hand from the wrist and out of the palm */
#define GRIP_AHEAD_M 0.070f
#define GRIP_OFF_PALM_M 0.030f
#define ARM_OUT_M 0.525f /* from shoulder to wrist */
#define AIMS_OVER_SHOULDER_M 0.05f /* the arrow lies at her cheek */
#define FINGERS_ON_NOCK_M 0.095f
#define ON_BACK_TILT 0.16f
#define TURNS_ROUND_RAD (-3.4f)
#define HUM_M 0.012f
#define HUM_HZ 23.0f
#define HUM_S 0.13f

typedef struct {
    Vec3 wrist, fingers, arrow; /* as in ArcheryPose */
} RightHand;

static const RightHand HANGS = { { 0.04f, -0.10f, -0.50f }, { 0.2f, 0, -1 }, { 0.3f, 0, -1 } };
static const RightHand AT_QUIVER = {
    { -0.05f, -0.05f, 0.24f }, { -0.7f, 0.1f, 0.3f }, { 0.05f, 0.08f, -1 } };
static const RightHand DRAWN_OUT = {
    { 0.10f, -0.20f, 0.40f }, { -0.1f, 0, 1 }, { 0.25f, -0.35f, -1 } };
static const RightHand BEFORE_HER = {
    { 0.25f, 0.06f, -0.17f }, { 0.6f, 0.8f, 0 }, { 0.35f, 1, -0.15f } };
/* flung back by the draw as the string goes, and it stays so for a moment */
static const RightHand FLUNG_OPEN = { { -0.03f, -0.45f, 0.03f }, { 0, -1, 0.15f }, { 0, 1, 0 } };

/* upright, turned as her breast */
static BodyAxes upright(const Skeleton *body) {
    const Vec3 fwd = vec3_norm((Vec3){ body->chest.fwd.x, body->chest.fwd.y, 0 });
    return (BodyAxes){ fwd, { -fwd.y, fwd.x, 0 }, { 0, 0, 1 } };
}

static Vec3 into_axes(const BodyAxes *axes, Vec3 v) {
    return (Vec3){ vec3_dot(v, axes->fwd), vec3_dot(v, axes->left), vec3_dot(v, axes->up) };
}

static Vec3 at_of(const Glide3 *glide) {
    return (Vec3){ glide->x.at, glide->y.at, glide->z.at };
}

static void glide_to(Glide3 *glide, Vec3 to, float in_s, float dt_s) {
    glide_on(&glide->x, to.x, in_s, dt_s);
    glide_on(&glide->y, to.y, in_s, dt_s);
    glide_on(&glide->z, to.z, in_s, dt_s);
}

static void hand_to(ArcheryPose *pose, const RightHand *to, float in_s, float dt_s) {
    glide_to(&pose->wrist, to->wrist, in_s, dt_s);
    glide_to(&pose->fingers, to->fingers, in_s, dt_s);
    glide_to(&pose->arrow, to->arrow, in_s, dt_s);
}

/* a hand that reaches for something in the world */
static RightHand hand_at(const Skeleton *body, Vec3 at, Vec3 arrow) {
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 reach = into_axes(&axes, vec3_sub(at, shoulder));
    const Vec3 fingers = vec3_norm(reach);
    return (RightHand){ vec3_sub(reach, vec3_scale(fingers, FINGERS_ON_NOCK_M)), fingers,
                        into_axes(&axes, arrow) };
}

static RightHand into_flame(const Archery *archery, const Skeleton *body) {
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 to = vec3_sub(archery->flame, shoulder);
    const Vec3 way = vec3_norm(to);
    const float far_m = clampf(vec3_len(to) - ARROW_LONG_M, 0.20f, 0.60f);
    return hand_at(body, vec3_add(shoulder, vec3_scale(way, far_m)), way);
}

/* The string has left her fingers: from here on her hand goes its own way. */
static void let_go(ArcheryPose *pose, const Skeleton *body) {
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, SIDE_RIGHT)];
    const Vec3 hand = body->joint[joint_of(JOINT_HAND, SIDE_RIGHT)];
    const Vec3 at = into_axes(&axes, vec3_sub(wrist, shoulder));
    const Vec3 points = into_axes(&axes, vec3_norm(vec3_sub(hand, wrist)));
    pose->wrist = (Glide3){ { at.x, 0, 0 }, { at.y, 0, 0 }, { at.z, 0, 0 } };
    pose->fingers = (Glide3){ { points.x, 0, 0 }, { points.y, 0, 0 }, { points.z, 0, 0 } };
}

/* First what she does with the bow, then what her right hand does. */
void archery_pose_step(Archery *archery, const Skeleton *body, float dt_s) {
    ArcheryPose *pose = &archery->pose;
    const ArcheryDoes does = archery->does;
    const float since_s = archery->since_s;
    const bool aims = does == ARCHERY_SETS || does == ARCHERY_DRAWS || does == ARCHERY_LOOSES;
    const bool holds = does != ARCHERY_AWAY && does != ARCHERY_PUTS &&
                       (does != ARCHERY_TAKES || since_s > ARCHERY_REACH_S);
    const bool is_at_bow = does != ARCHERY_AWAY;
    const float left_of = does == ARCHERY_LOOSES ? ARCHERY_LOOSE_S - since_s : 0;
    const bool lowers = does == ARCHERY_LOOSES && left_of < 0.55f;
    if (does == ARCHERY_LOOSES && pose->on_string.at > 0) {
        let_go(pose, body);
    }

    const bool is_up = aims && !lowers;
    const float since_grip_s = does == ARCHERY_TAKES ? since_s - ARCHERY_REACH_S : since_s;
    const float since_set_s = does == ARCHERY_SETS ? since_s : since_s + ARCHERY_SET_S;
    glide_on(&pose->left, is_at_bow, (is_at_bow ? ARCHERY_REACH_S : 0.45f) - since_s, dt_s);
    glide_on(&pose->in_hand, holds, ARCHERY_TAKE_S - ARCHERY_REACH_S - since_grip_s, dt_s);
    glide_on(&pose->up, is_up, is_up ? ARCHERY_SET_S + 0.35f - since_set_s : 0.5f, dt_s);
    const bool stands_side_on = aims || (does == ARCHERY_FETCHES && !archery->wants_fire);
    glide_on(&pose->side, stands_side_on && !lowers, 0.55f, dt_s);
    glide_on(&pose->turned, does == ARCHERY_LOOSES && !lowers ? TURNS_ROUND_RAD : 0,
             does == ARCHERY_LOOSES && !lowers ? fmaxf(0.34f - since_s, 0.05f) : 0.45f, dt_s);
    glide_on(&pose->on_string, does == ARCHERY_SETS || does == ARCHERY_DRAWS,
             does == ARCHERY_SETS ? ARCHERY_SET_S - since_s : 0, dt_s);
    if (does == ARCHERY_DRAWS) {
        glide_on(&pose->string_m, YUMI_DRAW_M, ARCHERY_DRAW_S - since_s, dt_s);
    } else if (does != ARCHERY_LOOSES) {
        pose->string_m = (Glide){ YUMI_BRACE_M, 0, 0 };
    }

    const float grasp_s = ARCHERY_GRASP_S - since_s;
    const bool is_free = does <= ARCHERY_READY || does == ARCHERY_PUTS;
    glide_on(&pose->right, !is_free || archery->has_arrow, is_free ? 0.45f : 0.22f, dt_s);
    glide_on(&pose->leans, 0, 0.4f, dt_s);
    switch (does) {
    case ARCHERY_FETCHES:
        if (grasp_s > 0) {
            hand_to(pose, &AT_QUIVER, grasp_s, dt_s);
        } else if (since_s < ARCHERY_GRASP_S + 0.24f) {
            hand_to(pose, &DRAWN_OUT, ARCHERY_GRASP_S + 0.28f - since_s, dt_s);
        } else {
            hand_to(pose, &BEFORE_HER, ARCHERY_FETCH_S - since_s, dt_s);
        }
        break;
    case ARCHERY_KINDLES: {
        const RightHand there = into_flame(archery, body);
        const bool goes = since_s < ARCHERY_KINDLE_S - 0.35f;
        hand_to(pose, goes ? &there : &BEFORE_HER,
                goes ? fmaxf(0.4f - since_s, 0.06f) : ARCHERY_KINDLE_S - since_s, dt_s);
        break;
    }
    case ARCHERY_LOOSES:
        hand_to(pose, lowers ? &HANGS : &FLUNG_OPEN,
                lowers ? left_of : fmaxf(0.16f - since_s, 0.05f),
                dt_s);
        break;
    case ARCHERY_PULLS: {
        const RightHand there = hand_at(body, archery->nock, archery->arrow_way);
        const float to_quiver_s = ARCHERY_PULL_S - 0.25f;
        const float up_m = archery->nock.z - body->joint[JOINT_PELVIS].z + 0.9f;
        const float low = clampf(1.1f - up_m, 0, 1);
        glide_on(&pose->leans, archery->has_arrow ? 0 : 0.8f * low, 0.3f, dt_s);
        if (!archery->has_arrow && since_s < ARCHERY_PULL_GRASP_S) {
            hand_to(pose, &there, fmaxf(ARCHERY_PULL_GRASP_S - since_s, dt_s), dt_s);
        } else if (since_s < to_quiver_s) {
            hand_to(pose, &AT_QUIVER, to_quiver_s - since_s, dt_s);
        } else {
            hand_to(pose, &HANGS, ARCHERY_PULL_S - since_s + 0.2f, dt_s);
        }
        break;
    }
    default: hand_to(pose, archery->has_arrow ? &BEFORE_HER : &HANGS, 0.4f, dt_s); break;
    }
}

void archery_stance(const Archery *archery, HeroStance *stance) {
    const float side = archery->pose.side.at;
    stance->pelvis_rad -= HIPS_SIDE_RAD * side;
    stance->chest_rad -= CHEST_SIDE_RAD * side;
    stance->split_m -= FEET_APART_M * side;
    stance->sink_m += SINKS_M * side;
    stance->steady = fmaxf(stance->steady, clampf(archery->pose.left.at, 0, 1));
    stance->lean += archery->pose.leans.at;
}

/* at the target as long as she aims and until the arrow has struck */
void archery_look(Archery *archery, HeroGait *gait) {
    HeroGaze *gaze = &gait->gaze;
    const bool aims = archery->does >= ARCHERY_SETS && archery->does <= ARCHERY_LOOSES;
    if (gaze->is_cued) {
        return;
    }
    if (aims || archery->does == ARCHERY_KINDLES) {
        const Vec3 way = aims ? archery->way
                              : vec3_sub(archery->flame, gait->body.joint[JOINT_HEAD]);
        *gaze = (HeroGaze){ .is_led = true,
                            .left_rad = remainderf(atan2f(way.y, way.x) - gait->heading_rad, TAU_F),
                            .up_rad = atan2f(way.z, hypotf(way.x, way.y)) };
    } else if (archery->pose.leads_gaze) {
        *gaze = (HeroGaze){ .is_led = fabsf(gait->look_up_rad) > 0.01f };
    }
    archery->pose.leads_gaze = gaze->is_led;
}

static Vec3 square_to(Vec3 v, Vec3 to) {
    return vec3_norm(vec3_sub(v, vec3_scale(to, vec3_dot(v, to))));
}

static YumiPlace on_her_back(const Skeleton *body) {
    const BodyAxes *chest = &body->chest;
    const Vec3 up = vec3_norm(body_axes_vector(chest, (Vec3){ 0, ON_BACK_TILT, 1 }));
    return (YumiPlace){ vec3_add(body->joint[JOINT_NECK],
                                 body_axes_vector(chest, (Vec3){ -0.20f, 0.10f, -0.42f })),
                        square_to(chest->fwd, up), up };
}

/* the grip in her hand: as she is, so the bow never slips */
static Vec3 gripped(const Skeleton *body, Vec3 palm) {
    const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, SIDE_LEFT)];
    const Vec3 fingers =
        vec3_norm(vec3_sub(body->joint[joint_of(JOINT_HAND, SIDE_LEFT)], wrist));
    return vec3_add(wrist, vec3_add(vec3_scale(fingers, GRIP_AHEAD_M),
                                    vec3_scale(palm, GRIP_OFF_PALM_M)));
}

/* Her left arm goes to where the bow is on her back, and with it to where it belongs. */
static void hold_bow(Archery *archery, Skeleton *body) {
    const ArcheryPose *pose = &archery->pose;
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_LEFT)];
    const float up = clampf(pose->up.at, 0, 1), in_hand = clampf(pose->in_hand.at, 0, 1);
    const YumiPlace back = on_her_back(body);
    const Vec3 way = archery->way;
    const Vec3 low_ahead = vec3_norm(body_axes_vector(&axes, (Vec3){ 1, 0.15f, -0.25f }));
    const Vec3 ahead = vec3_norm(vec3_lerp(low_ahead, way, up));
    const Vec3 tilted = vec3_lerp(body_axes_vector(&axes, (Vec3){ 0.35f, 0, 1 }), axes.up, up);
    const Vec3 upwards = square_to(tilted, ahead), palm = vec3_cross(ahead, upwards);

    /* in the saddle clear of her knee and of the horse's neck */
    const Vec3 hangs = archery->rides ? (Vec3){ 0.20f, 0.34f, -0.30f } : (Vec3){ 0.14f, 0.13f, -0.46f };
    const Vec3 low = body_axes_vector(&axes, hangs);
    const Vec3 out = vec3_add(vec3_scale(way, ARM_OUT_M), (Vec3){ 0, 0, AIMS_OVER_SHOULDER_M });
    const Vec3 held = vec3_add(shoulder, vec3_lerp(low, out, up));
    const Vec3 behind = vec3_sub(back.grip, vec3_scale(axes.fwd, -GRIP_AHEAD_M));
    const Vec3 low_pole = body_axes_vector(&axes, (Vec3){ -0.7f, 0.5f, -0.2f });
    const Vec3 out_pole = vec3_add(vec3_scale(palm, -0.6f), (Vec3){ 0, 0, -0.8f });
    const Vec3 fingers = vec3_norm(vec3_lerp(vec3_scale(axes.fwd, -1), ahead, in_hand));
    skeleton_reach(body, SIDE_LEFT,
                   &(ArmGoal){ .wrist = vec3_lerp(behind, held, in_hand),
                               .fingers = fingers,
                               .pole = vec3_lerp(low_pole, out_pole, up),
                               .share = clampf(pose->left.at, 0, 1),
                               .palm = palm,
                               .cups = 1,
                               .shuts = 1 });
    YumiPlace now = back;
    if (in_hand > 0) {
        const float s = sinf(pose->turned.at), c = cosf(pose->turned.at);
        const Vec3 turned =
            vec3_add(vec3_scale(ahead, c), vec3_scale(vec3_cross(upwards, ahead), s));
        now.up = vec3_norm(vec3_lerp(back.up, upwards, in_hand));
        now.ahead = square_to(vec3_lerp(back.ahead, turned, in_hand), now.up);
        now.grip = gripped(body, palm);
        /* until her fingers have closed round it, and as they let go of it on her back */
        now.grip = vec3_lerp(back.grip, now.grip, shape_smooth(0, 0.25f, in_hand));
    }
    archery->bow = now;
}

/* On the string her fingers are where the nock is; off it they go their own way. */
static void hold_string(Archery *archery, Skeleton *body) {
    const ArcheryPose *pose = &archery->pose;
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const float on = clampf(pose->on_string.at, 0, 1), up = clampf(pose->up.at, 0, 1);
    const Vec3 ahead = archery->bow.ahead;
    const Vec3 nock = vec3_sub(archery->bow.grip, vec3_scale(ahead, archery->string_m));
    const Vec3 free = vec3_add(shoulder, body_axes_vector(&axes, at_of(&pose->wrist)));
    const Vec3 points = vec3_norm(body_axes_vector(&axes, at_of(&pose->fingers)));
    const Vec3 on_wrist = vec3_sub(nock, vec3_scale(ahead, FINGERS_ON_NOCK_M));
    const Vec3 fingers = vec3_norm(vec3_lerp(points, ahead, on));
    /* her elbow goes back and a little up as she draws */
    const Vec3 hangs = body_axes_vector(&axes, (Vec3){ -0.3f, -0.8f, -0.4f });
    const Vec3 drawn = vec3_add(vec3_scale(ahead, -1), (Vec3){ 0, 0, 0.25f });
    const Vec3 left_of = square_to(vec3_cross(axes.up, fingers), fingers);
    skeleton_reach(body, SIDE_RIGHT,
                   &(ArmGoal){ .wrist = vec3_lerp(free, on_wrist, on),
                               .fingers = fingers,
                               .pole = vec3_lerp(hangs, drawn, on * up),
                               .share = clampf(pose->right.at, 0, 1),
                               .palm = left_of,
                               .cups = 1,
                               .shuts = archery->has_arrow ? 0.85f : 0.1f });
    if (archery->does == ARCHERY_PULLS && !archery->has_arrow) {
        return; /* the arrow is still where it sticks */
    }
    const Vec3 hand = vec3_add(body->joint[joint_of(JOINT_WRIST, SIDE_RIGHT)],
                               vec3_scale(fingers, FINGERS_ON_NOCK_M));
    const Vec3 held = vec3_norm(body_axes_vector(&axes, at_of(&pose->arrow)));
    /* let go of, it stays on the string, wherever her fingers are */
    const float rests = archery->does == ARCHERY_LOOSES ? 1 : on;
    archery->nock = vec3_lerp(hand, nock, rests);
    archery->arrow_way = vec3_norm(vec3_lerp(held, ahead, rests));
}

float archery_string_s(float string_m) {
    return 0.5f * PI_F * (string_m - YUMI_BRACE_M) / yumi_speed_mps(string_m);
}

/* Drawn: as far as her hand has it. Let go: a quarter of a swing to its rest, then it hums. */
static float string_now_m(const Archery *archery) {
    const float drawn_m = archery->pose.string_m.at;
    if (archery->does != ARCHERY_LOOSES) {
        const float holds = shape_smooth(0.97f * YUMI_DRAW_M, YUMI_DRAW_M, drawn_m);
        return drawn_m + TREMBLES_M * holds * sinf(41 * archery->since_s);
    }
    const float goes_s = archery_string_s(drawn_m), since_s = archery->since_s;
    if (since_s < goes_s) {
        const float share = cosf(0.5f * PI_F * since_s / goes_s);
        return YUMI_BRACE_M + (drawn_m - YUMI_BRACE_M) * share;
    }
    const float hums_s = since_s - goes_s;
    return YUMI_BRACE_M + HUM_M * expf(-hums_s / HUM_S) * sinf(TAU_F * HUM_HZ * hums_s);
}

float archery_arms(Archery *archery, Skeleton *body) {
    if (!archery->is_worn) {
        return 0;
    }
    archery->was_bow = archery->bow;
    archery->was_string_m = archery->string_m;
    archery->was_nock = archery->nock;
    archery->was_arrow_way = archery->arrow_way;
    archery->string_m = string_now_m(archery);
    hold_bow(archery, body);
    hold_string(archery, body);
    return clampf(archery->pose.left.at, 0, 1);
}
