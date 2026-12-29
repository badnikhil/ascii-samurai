#include "archery.h"

#include "archery_hand.h"
#include "arrows.h"
#include "hero_shape.h"

/* The long draw of kyudo from memory, simplified: feet apart and side on, the nock set on the
 * string before her breast, both hands up over her brow, then down and apart, the right elbow
 * leading, until the arrow lies by her cheek and the string behind her ear; the right hand flies
 * straight back, the bow turns round in the left one, she stays so and lowers. No archer was
 * recorded. TASTE, by eye: all the postures and times here. */

/* her breast to the right, after feet and hips */
#define CHEST_FETCHES_RAD 0.74f
#define CHEST_SETS_RAD 0.32f
#define CHEST_DRAWN_RAD 0.54f
#define CHEST_LOOSED_RAD 0.68f
#define TURNS_ROUND_RAD (-3.4f) /* the bow in her loose hand, after the shot */

/* the arrows in the quiver stand out of it so far; she pulls one out so far before her hand goes
 * over her shoulder */
#define ARROW_STANDS_OUT_M 0.21f
#define PULLED_M 0.34f

/* seconds of ARCHERY_FETCHES: the arrow is pulled out, its tip has left the quiver, her hand is over
 * her shoulder, the tip has swung round before her */
#define PULLED_S 0.60f
#define TIP_FREE_S 0.72f
#define OVER_SHOULDER_S 0.80f
#define SWINGS_ROUND_S 0.82f
#define ON_STRING_S 0.18f /* of ARCHERY_SETS */
#define RAISED_S 0.18f    /* of ARCHERY_DRAWS: both hands are highest, */
#define BOW_OUT_S 0.88f   /* and her left arm is out, a moment before the string is back */
/* of ARCHERY_LOOSES. Each goal but the last is left before it is reached: her hand never stops. */
#define TURNS_OVER_S 0.11f
#define OPENS_S 0.42f
#define SINKS_FROM_S 0.20f
#define SINKS_S 0.95f
#define SINKS_WAYS_S 0.72f /* how her hand is turned */
#define HANGS_FROM_S 0.62f
#define HANGS_S 1.60f
#define LOWERS_S 0.60f /* before its end: the bow */

/* her left wrist from its shoulder: along the shot, right of it, up */
static const Vec3 BOW_SETS = { 0.22f, 0.30f, -0.20f };
static const Vec3 BOW_RAISED = { 0.22f, 0.24f, 0.35f };
static const Vec3 BOW_OUT = { 0.530f, 0.130f, 0.10f };

typedef struct {
    Vec3 wrist, fingers, palm, elbow, arrow; /* as in ArcheryHand */
} RightHand;

static const RightHand HANGS = { { 0.04f, -0.10f, -0.50f },
                                 { 0.2f, 0, -1 },
                                 { 0, 1, 0 },
                                 { -0.6f, -0.5f, 0 },
                                 { 0.3f, 0, -1 } };
static const RightHand OVER_SHOULDER = { { 0.32f, -0.15f, 0.26f },
                                         { 0.4f, 0.1f, 0.5f },
                                         { -0.6f, 0.2f, 0.4f },
                                         { 0.4f, -0.8f, -0.3f },
                                         { 0.2f, -0.5f, -0.9f } };
static const RightHand BEFORE_HER = { { 0.27f, 0.04f, -0.15f },
                                      { 0.6f, 0.8f, 0 },
                                      { -0.8f, 0.6f, 0 },
                                      { -0.3f, -0.8f, -0.4f },
                                      { 0.4f, 1, -0.1f } };
/* After the shot her hand goes straight back on the line of the draw. The forearm swings round
 * outside the elbow and the fingers trail after it, palm to the ground; then the arm sinks. */
static const RightHand TURNS_OVER = { { 0.02f, -0.54f, 0.01f },
                                      { 1, -0.1f, -0.45f },
                                      { -0.4f, 0, -1 },
                                      { -0.9f, -0.5f, -0.5f },
                                      { 0, 1, 0 } };
static const RightHand OPENS_BACK = { { 0.02f, -0.54f, 0.01f },
                                      { 0.30f, -1, -0.10f },
                                      { 0.1f, -0.2f, -1 },
                                      { -0.7f, 0, -0.6f },
                                      { 0, 1, 0 } };
static const RightHand SINKS = { { 0.04f, -0.42f, -0.33f },
                                 { 0.2f, -0.6f, -0.9f },
                                 { 0.2f, 0.7f, -0.6f },
                                 { -0.6f, -0.2f, -0.4f },
                                 { 0, 1, 0 } };

static Vec3 into_axes(const BodyAxes *axes, Vec3 v) {
    return (Vec3){ vec3_dot(v, axes->fwd), vec3_dot(v, axes->left), vec3_dot(v, axes->up) };
}

static Glide3 rests_at(Vec3 at) {
    return (Glide3){ { at.x, 0, 0 }, { at.y, 0, 0 }, { at.z, 0, 0 } };
}

static void glide_to(Glide3 *glide, Vec3 to, float in_s, float dt_s) {
    glide_on(&glide->x, to.x, in_s, dt_s);
    glide_on(&glide->y, to.y, in_s, dt_s);
    glide_on(&glide->z, to.z, in_s, dt_s);
}

/* how her hand is turned */
static void ways_to(ArcheryPose *pose, const RightHand *to, float in_s, float dt_s) {
    glide_to(&pose->hand.fingers, to->fingers, in_s, dt_s);
    glide_to(&pose->hand.palm, to->palm, in_s, dt_s);
    glide_to(&pose->hand.elbow, to->elbow, in_s, dt_s);
    glide_to(&pose->hand.arrow, to->arrow, in_s, dt_s);
}

static void hand_to(ArcheryPose *pose, const RightHand *to, float in_s, float dt_s) {
    glide_to(&pose->hand.wrist, to->wrist, in_s, dt_s);
    ways_to(pose, to, in_s, dt_s);
}

/* a hand whose fingers are at a nock in the world; fingers and arrow in the world as well */
static RightHand hand_at(const Skeleton *body, Vec3 nock, Vec3 fingers, Vec3 arrow) {
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    /* it turns about the axis of her shoulders, and looks at her when it is up */
    const Vec3 palm = square_to(vec3_cross(fingers, axes.left), fingers);
    const Vec3 wrist = vec3_sub(nock, to_nock(fingers, palm));
    return (RightHand){ into_axes(&axes, vec3_sub(wrist, shoulder)), into_axes(&axes, fingers),
                        into_axes(&axes, palm), { -0.3f, -0.8f, -0.4f }, into_axes(&axes, arrow) };
}

QuiverPlace archery_quiver(const BodyAxes *chest, Vec3 neck) {
    return (QuiverPlace){ vec3_add(neck, body_axes_vector(chest, (Vec3){ -0.19f, -0.17f, -0.12f })),
                          vec3_norm(body_axes_vector(chest, (Vec3){ -0.04f, -0.32f, 1 })) };
}

/* her fingers at an arrow that is so far out of the quiver */
static RightHand at_quiver(const Skeleton *body, float out_m) {
    const QuiverPlace quiver = archery_quiver(&body->chest, body->joint[JOINT_NECK]);
    const Vec3 nock =
        vec3_add(quiver.mouth, vec3_scale(quiver.up, ARROW_STANDS_OUT_M + out_m));
    const float up = out_m / PULLED_M;
    const Vec3 fingers = vec3_norm(
        body_axes_vector(&body->chest, (Vec3){ -0.7f, -0.1f, lerpf(-0.45f, 0.6f, up) }));
    RightHand hand = hand_at(body, nock, fingers, vec3_scale(quiver.up, -1));
    hand.elbow = (Vec3){ 0.8f, -0.6f, 0.3f };
    return hand;
}

static RightHand into_flame(const Archery *archery, const Skeleton *body) {
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 to = vec3_sub(archery->flame, shoulder);
    const Vec3 way = vec3_norm(to);
    const float far_m = clampf(vec3_len(to) - ARROW_LONG_M, 0.20f, 0.60f);
    return hand_at(body, vec3_add(shoulder, vec3_scale(way, far_m)), way, way);
}

/* The string has left her fingers: from here on her hand goes its own way. It is pulled no more, but
 * her arm still pulls: it is at its fastest now, and slows down evenly until the arm is open. */
static void let_go(ArcheryPose *pose, const Skeleton *body) {
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 elbow = body->joint[joint_of(JOINT_ELBOW, SIDE_RIGHT)];
    const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, SIDE_RIGHT)];
    const Vec3 hand = body->joint[joint_of(JOINT_HAND, SIDE_RIGHT)];
    const Vec3 at = into_axes(&axes, vec3_sub(wrist, shoulder));
    const Vec3 mps = vec3_scale(vec3_sub(OPENS_BACK.wrist, at), 2 / OPENS_S);
    pose->hand.wrist = (Glide3){ { at.x, mps.x, 0 }, { at.y, mps.y, 0 }, { at.z, mps.z, 0 } };
    pose->hand.fingers = rests_at(into_axes(&axes, vec3_norm(vec3_sub(hand, wrist))));
    pose->hand.palm = rests_at(into_axes(&axes, body->hand[SIDE_RIGHT].palm));
    pose->hand.elbow = rests_at(into_axes(&axes, vec3_norm(vec3_sub(elbow, shoulder))));
}

/* she has begun to lower the bow */
static bool lowers(const Archery *archery) {
    return archery->does == ARCHERY_LOOSES && archery->since_s > ARCHERY_LOOSE_S - LOWERS_S;
}

static void step_trunk(Archery *archery, float dt_s) {
    ArcheryPose *pose = &archery->pose;
    const float since_s = archery->since_s;
    float side = 0, chest = 0, leans = 0, tips = 0, chest_in_s = 0.5f, leans_in_s = 0.4f;
    switch (archery->does) {
    case ARCHERY_TAKES:
    case ARCHERY_PUTS: /* her left shoulder goes back to the bow */
        chest = since_s < ARCHERY_REACH_S ? -0.30f : 0.05f;
        chest_in_s = 0.3f;
        break;
    case ARCHERY_FETCHES:
        side = !archery->wants_fire;
        chest = since_s < TIP_FREE_S ? CHEST_FETCHES_RAD * side + 0.10f : CHEST_SETS_RAD * side;
        chest_in_s = since_s < TIP_FREE_S ? fmaxf(0.48f - since_s, 0.1f) : 0.35f;
        leans = since_s < PULLED_S ? -0.05f : 0.05f;
        break;
    case ARCHERY_SETS:
        side = tips = 1;
        chest = CHEST_SETS_RAD;
        leans = -0.03f;
        break;
    case ARCHERY_DRAWS:
        side = tips = 1;
        chest = CHEST_DRAWN_RAD;
        chest_in_s = fmaxf(ARCHERY_DRAW_S - 0.1f - since_s, 0.1f);
        break;
    case ARCHERY_LOOSES:
        side = tips = !lowers(archery);
        chest = CHEST_LOOSED_RAD * side;
        chest_in_s = side > 0 ? fmaxf(0.4f - since_s, 0.1f) : 0.8f;
        break;
    case ARCHERY_AWAY:
    case ARCHERY_READY:
    case ARCHERY_KINDLES:
    case ARCHERY_PULLS: break; /* how far down is for step_right to say */
    }
    glide_on(&pose->side, side, side > 0 ? 0.42f : 0.95f, dt_s);
    glide_on(&pose->chest, chest, chest_in_s, dt_s);
    glide_on(&pose->tips, tips, tips > 0 ? 0.35f : 0.5f, dt_s);
    glide_on(&pose->leans, leans, leans_in_s, dt_s);
}

static void step_bow(Archery *archery, float dt_s) {
    ArcheryPose *pose = &archery->pose;
    const ArcheryDoes does = archery->does;
    const float since_s = archery->since_s;
    const bool is_at_bow = does != ARCHERY_AWAY;
    const bool holds = is_at_bow && does != ARCHERY_PUTS &&
                       (does != ARCHERY_TAKES || since_s > ARCHERY_REACH_S);
    const float since_grip_s = does == ARCHERY_TAKES ? since_s - ARCHERY_REACH_S : since_s;
    glide_on(&pose->left, is_at_bow, (is_at_bow ? ARCHERY_REACH_S : 0.45f) - since_s, dt_s);
    glide_on(&pose->in_hand, holds, ARCHERY_TAKE_S - ARCHERY_REACH_S - since_grip_s, dt_s);
    const bool opens = does == ARCHERY_AWAY || (does == ARCHERY_TAKES && since_s < 0.24f) ||
                       (does == ARCHERY_PUTS && since_s > ARCHERY_TAKE_S - ARCHERY_REACH_S);
    const bool is_loose = does == ARCHERY_LOOSES && !lowers(archery);
    glide_on(&pose->shuts[SIDE_LEFT], opens ? 0.1f : is_loose ? 0.72f : 1, 0.13f, dt_s);
    glide_on(&pose->turned, is_loose ? TURNS_ROUND_RAD : 0,
             is_loose ? fmaxf(0.36f - since_s, 0.05f) : 0.45f, dt_s);

    const bool goes_to_string =
        does == ARCHERY_FETCHES && !archery->wants_fire && since_s > PULLED_S;
    const bool is_up = goes_to_string || does == ARCHERY_SETS || does == ARCHERY_DRAWS || is_loose;
    const float till_set_s = does == ARCHERY_FETCHES ? ARCHERY_FETCH_S - since_s : 0.22f - since_s;
    glide_on(&pose->up, is_up, is_up ? fmaxf(till_set_s, 0.05f) : 0.8f, dt_s);
    if (does == ARCHERY_SETS && pose->on_string.at > 0.9f) {
        glide_to(&pose->bow, BOW_RAISED, ARCHERY_SET_S + RAISED_S - since_s, dt_s);
    } else if (does == ARCHERY_DRAWS && since_s < 0.7f * RAISED_S) {
        glide_to(&pose->bow, BOW_RAISED, RAISED_S - since_s, dt_s);
    } else if (does == ARCHERY_DRAWS || does == ARCHERY_LOOSES) {
        glide_to(&pose->bow, BOW_OUT, fmaxf(BOW_OUT_S - since_s, 0.05f), dt_s);
    } else if (pose->up.at <= 0) {
        pose->bow = rests_at(BOW_SETS);
    } else {
        glide_to(&pose->bow, BOW_SETS, 0.3f, dt_s);
    }
}

static void step_string(Archery *archery, float dt_s) {
    ArcheryPose *pose = &archery->pose;
    const ArcheryDoes does = archery->does;
    const float since_s = archery->since_s;
    const bool sets = does == ARCHERY_SETS ||
                      (does == ARCHERY_FETCHES && !archery->wants_fire && since_s > TIP_FREE_S);
    const float till_s = does == ARCHERY_FETCHES ? ARCHERY_FETCH_S + ON_STRING_S - since_s
                         : pose->on_string.at > 0.3f ? ON_STRING_S - since_s
                                                     : ARCHERY_SET_S - 0.12f - since_s;
    glide_on(&pose->on_string, sets || does == ARCHERY_DRAWS,
             sets && pose->on_string.at < 1 ? till_s : 0, dt_s);
    if (does == ARCHERY_DRAWS) {
        glide_on(&pose->string_m, YUMI_DRAW_M, ARCHERY_DRAW_S - since_s, dt_s);
    } else if (does != ARCHERY_LOOSES) {
        pose->string_m = (Glide){ YUMI_BRACE_M, 0, 0 };
    }
}

static void step_right(Archery *archery, const Skeleton *body, float dt_s) {
    ArcheryPose *pose = &archery->pose;
    const ArcheryDoes does = archery->does;
    const float since_s = archery->since_s, grasp_s = ARCHERY_GRASP_S - since_s;
    const bool is_free = does <= ARCHERY_READY || does == ARCHERY_PUTS;
    glide_on(&pose->right, !is_free || archery->has_arrow, is_free ? 0.45f : 0.22f, dt_s);
    const bool pinches = does == ARCHERY_LOOSES  ? false
                         : does == ARCHERY_FETCHES ? grasp_s < 0.09f
                                                   : archery->has_arrow;
    glide_on(&pose->shuts[SIDE_RIGHT], pinches ? 1 : 0.05f, does == ARCHERY_LOOSES ? 0.05f : 0.1f,
             dt_s);
    switch (does) {
    case ARCHERY_FETCHES: {
        const RightHand there = at_quiver(body, grasp_s > 0 ? 0 : PULLED_M);
        if (grasp_s > 0) {
            hand_to(pose, &there, grasp_s, dt_s);
        } else if (since_s < PULLED_S) {
            hand_to(pose, &there, PULLED_S + 0.05f - since_s, dt_s);
        } else if (since_s < TIP_FREE_S + 0.04f) {
            hand_to(pose, &OVER_SHOULDER, OVER_SHOULDER_S - since_s, dt_s);
        } else {
            hand_to(pose, &BEFORE_HER, fmaxf(ARCHERY_FETCH_S + 0.05f - since_s, dt_s), dt_s);
        }
        if (since_s < TIP_FREE_S) { /* its other end is still in the quiver */
            const BodyAxes axes = upright(body);
            const QuiverPlace quiver = archery_quiver(&body->chest, body->joint[JOINT_NECK]);
            pose->hand.arrow =
                rests_at(into_axes(&axes, vec3_norm(vec3_sub(quiver.mouth, archery->nock))));
        } else if (since_s < SWINGS_ROUND_S) { /* down past her right side, and up before her */
            glide_to(&pose->hand.arrow, OVER_SHOULDER.arrow, SWINGS_ROUND_S + 0.03f - since_s, dt_s);
        }
        break;
    }
    case ARCHERY_KINDLES: {
        const RightHand there = into_flame(archery, body);
        const bool goes = since_s < ARCHERY_KINDLE_S - 0.35f;
        hand_to(pose, goes ? &there : &BEFORE_HER,
                goes ? fmaxf(0.4f - since_s, 0.06f) : ARCHERY_KINDLE_S - since_s, dt_s);
        break;
    }
    case ARCHERY_LOOSES:
        if (since_s < SINKS_FROM_S) {
            glide_to(&pose->hand.wrist, OPENS_BACK.wrist, OPENS_S - since_s, dt_s);
            if (since_s < TURNS_OVER_S) {
                ways_to(pose, &TURNS_OVER, 2 * TURNS_OVER_S - since_s, dt_s);
            } else {
                ways_to(pose, &OPENS_BACK, OPENS_S - since_s, dt_s);
            }
        } else if (since_s < HANGS_FROM_S) {
            glide_to(&pose->hand.wrist, SINKS.wrist, SINKS_S - since_s, dt_s);
            ways_to(pose, &SINKS, SINKS_WAYS_S - since_s, dt_s);
        } else {
            hand_to(pose, &HANGS, HANGS_S - since_s, dt_s);
        }
        break;
    case ARCHERY_PULLS: {
        const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
        const RightHand there =
            hand_at(body, archery->nock, vec3_norm(vec3_sub(archery->nock, shoulder)),
                    archery->arrow_way);
        const RightHand back = at_quiver(body, 0);
        const float to_quiver_s = ARCHERY_PULL_S - 0.25f;
        const float up_m = archery->nock.z - body->joint[JOINT_PELVIS].z + 0.9f;
        const float low = clampf(1.1f - up_m, 0, 1);
        glide_on(&pose->leans, archery->has_arrow ? 0 : 0.8f * low, 0.3f, dt_s);
        if (!archery->has_arrow && since_s < ARCHERY_PULL_GRASP_S) {
            hand_to(pose, &there, fmaxf(ARCHERY_PULL_GRASP_S - since_s, dt_s), dt_s);
        } else if (since_s < to_quiver_s) {
            hand_to(pose, &back, to_quiver_s - since_s, dt_s);
        } else {
            hand_to(pose, &HANGS, ARCHERY_PULL_S - since_s + 0.2f, dt_s);
        }
        break;
    }
    default: hand_to(pose, archery->has_arrow ? &BEFORE_HER : &HANGS, 0.5f, dt_s); break;
    }
}

void archery_pose_step(Archery *archery, const Skeleton *body, float dt_s) {
    if (archery->does == ARCHERY_LOOSES && archery->pose.on_string.at > 0) {
        let_go(&archery->pose, body);
    }
    step_trunk(archery, dt_s);
    step_bow(archery, dt_s);
    step_string(archery, dt_s);
    step_right(archery, body, dt_s);
}
