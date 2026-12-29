#include "archery.h"

#include "arrows.h"
#include "hero_shape.h"
#include "rotation.h"

/* The long draw of kyudo from memory, simplified: feet apart and side on, the nock set on the
 * string before her breast, both hands up over her brow, then down and apart, the right elbow
 * leading, until the arrow lies by her cheek and the string behind her ear; the right hand flies
 * straight back, the bow turns round in the left one, she stays so and lowers. No archer was
 * recorded. TASTE, by eye: all the postures and times here. */

/* side on: feet and hips first, her breast after them and farther */
#define HIPS_SIDE_RAD 0.35f
#define CHEST_FETCHES_RAD 0.74f
#define CHEST_SETS_RAD 0.32f
#define CHEST_DRAWN_RAD 0.60f
#define CHEST_LOOSED_RAD 0.80f
#define CHEST_STAYS_RAD 0.71f
#define FEET_APART_M 0.42f /* the left one towards the target */
#define SINKS_M 0.045f
#define HIPS_RISE_WITH_HANDS 0.10f
#define TREMBLES_M 0.0025f /* the string at full draw */
#define BREATHES_M 0.006f  /* and both hands */
#define BREATH_S 2.4f

/* what she holds, in her hand: along it from the wrist, towards the thumb, out of the palm */
#define GRIP_AHEAD_M 0.070f
#define GRIP_OFF_PALM_M 0.030f
#define NOCK_AHEAD_M 0.082f /* between thumb and bent forefinger */
#define NOCK_THUMB_M 0.018f
#define NOCK_OFF_PALM_M 0.040f

#define ON_BACK_TILT 0.16f
#define ROUND_HER_M 0.20f    /* the bow comes round her side from her back, not through her */
#define BOW_LEANS 0.36f      /* tangent: its upper end away from her hat */
#define ARROW_ASIDE_M 0.017f /* it lies beside the wood */
#define TURNS_ROUND_RAD (-3.4f)
#define KICKS_M 0.045f /* the bow hand, as the pull of the string is gone */
#define KICK_NODS 0.16f /* tangent: and the upper end of the bow goes ahead */
#define KICK_S 0.075f
#define HUM_M 0.012f
#define HUM_HZ 23.0f
#define HUM_S 0.13f
#define HEAD_TIPS_RAD 0.16f
#define HAT_TIPS_RAD 0.30f

/* the arrows in the quiver stand out of it so far; she pulls one out so far before her hand goes
 * over her shoulder, and then its tip is free */
#define ARROW_STANDS_OUT_M 0.21f
#define PULLED_M 0.34f
#define PULLED_S 0.60f
#define OVER_SHOULDER_S 0.80f
#define TIP_FREE_S 0.72f
#define SWINGS_ROUND_S 0.82f
#define LOOKS_AT_HANDS_S 0.45f
#define LOOKS_UP_S 0.10f /* of ARCHERY_SETS */
#define ON_STRING_S 0.18f /* of it */
#define RAISED_S 0.18f /* of ARCHERY_DRAWS */
#define BOW_OUT_S 0.88f
#define FLUNG_S 0.23f /* of ARCHERY_LOOSES */
#define LOWERS_S 0.60f /* before the end of ARCHERY_LOOSES */

/* her left wrist from its shoulder: along the shot, right of it, up */
static const Vec3 BOW_SETS = { 0.22f, 0.30f, -0.20f };
static const Vec3 BOW_RAISED = { 0.22f, 0.24f, 0.35f };
static const Vec3 BOW_OUT = { 0.535f, 0.105f, 0.10f };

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
/* flung back by the draw as the string goes: first the forearm turns over the elbow */
static const RightHand FLIES_BACK = { { 0.04f, -0.26f, 0.16f },
                                      { 0.1f, -0.5f, 1 },
                                      { 0.6f, 0.7f, 0.2f },
                                      { -0.1f, -0.5f, -1 },
                                      { 0, 1, 0 } };
static const RightHand FLUNG_OPEN = { { 0.00f, -0.50f, 0.05f },
                                      { 0.1f, -1, 0.10f },
                                      { 1, 0, -0.35f },
                                      { -0.2f, 0, -1 },
                                      { 0, 1, 0 } };

/* and the pull is out of it */
static const RightHand SINKS_OPEN = { { 0.02f, -0.52f, -0.06f },
                                      { 0.1f, -1, -0.30f },
                                      { 1, 0.1f, -0.5f },
                                      { -0.2f, 0, -1 },
                                      { 0, 1, 0 } };

/* upright, turned as her breast */
static BodyAxes upright(const Skeleton *body) {
    const Vec3 fwd = vec3_norm((Vec3){ body->chest.fwd.x, body->chest.fwd.y, 0 });
    return (BodyAxes){ fwd, { -fwd.y, fwd.x, 0 }, { 0, 0, 1 } };
}

static Vec3 into_axes(const BodyAxes *axes, Vec3 v) {
    return (Vec3){ vec3_dot(v, axes->fwd), vec3_dot(v, axes->left), vec3_dot(v, axes->up) };
}

static Vec3 square_to(Vec3 v, Vec3 to) {
    return vec3_norm(vec3_sub(v, vec3_scale(to, vec3_dot(v, to))));
}

static Vec3 at_of(const Glide3 *glide) {
    return (Vec3){ glide->x.at, glide->y.at, glide->z.at };
}

static Glide3 rests_at(Vec3 at) {
    return (Glide3){ { at.x, 0, 0 }, { at.y, 0, 0 }, { at.z, 0, 0 } };
}

static void glide_to(Glide3 *glide, Vec3 to, float in_s, float dt_s) {
    glide_on(&glide->x, to.x, in_s, dt_s);
    glide_on(&glide->y, to.y, in_s, dt_s);
    glide_on(&glide->z, to.z, in_s, dt_s);
}

static void hand_to(ArcheryPose *pose, const RightHand *to, float in_s, float dt_s) {
    glide_to(&pose->hand.wrist, to->wrist, in_s, dt_s);
    glide_to(&pose->hand.fingers, to->fingers, in_s, dt_s);
    glide_to(&pose->hand.palm, to->palm, in_s, dt_s);
    glide_to(&pose->hand.elbow, to->elbow, in_s, dt_s);
    glide_to(&pose->hand.arrow, to->arrow, in_s, dt_s);
}

/* from the wrist to the nock in a right hand */
static Vec3 to_nock(Vec3 fingers, Vec3 palm) {
    const Vec3 thumb = vec3_cross(fingers, palm);
    return vec3_add(vec3_scale(fingers, NOCK_AHEAD_M),
                    vec3_add(vec3_scale(thumb, NOCK_THUMB_M), vec3_scale(palm, NOCK_OFF_PALM_M)));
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

/* The string has left her fingers: from here on her hand goes its own way. */
static void let_go(ArcheryPose *pose, const Skeleton *body) {
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_RIGHT)];
    const Vec3 elbow = body->joint[joint_of(JOINT_ELBOW, SIDE_RIGHT)];
    const Vec3 wrist = body->joint[joint_of(JOINT_WRIST, SIDE_RIGHT)];
    const Vec3 hand = body->joint[joint_of(JOINT_HAND, SIDE_RIGHT)];
    pose->hand.wrist = rests_at(into_axes(&axes, vec3_sub(wrist, shoulder)));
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
        chest = (since_s < 0.14f ? CHEST_LOOSED_RAD : CHEST_STAYS_RAD) * side;
        chest_in_s = since_s < 0.14f ? 0.17f - since_s : 0.6f;
        break;
    case ARCHERY_AWAY:
    case ARCHERY_READY:
    case ARCHERY_KINDLES:
    case ARCHERY_PULLS: break; /* how far down is for step_right to say */
    }
    glide_on(&pose->side, side, side > 0 ? 0.42f : 0.75f, dt_s);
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
    glide_on(&pose->up, is_up, is_up ? fmaxf(till_set_s, 0.05f) : 0.55f, dt_s);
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
        if (lowers(archery)) {
            hand_to(pose, &HANGS, ARCHERY_LOOSE_S + 0.1f - since_s, dt_s);
        } else if (since_s < 0.06f) {
            hand_to(pose, &FLIES_BACK, 0.09f - since_s, dt_s);
        } else {
            const bool flies = since_s < FLUNG_S;
            hand_to(pose, flies ? &FLUNG_OPEN : &SINKS_OPEN,
                    fmaxf((flies ? FLUNG_S : 0.75f) - since_s, dt_s), dt_s);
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
    default: hand_to(pose, archery->has_arrow ? &BEFORE_HER : &HANGS, 0.4f, dt_s); break;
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

void archery_stance(const Archery *archery, HeroStance *stance) {
    const ArcheryPose *pose = &archery->pose;
    const float side = pose->side.at;
    stance->pelvis_rad -= HIPS_SIDE_RAD * side;
    stance->chest_rad -= pose->chest.at;
    stance->split_m -= FEET_APART_M * side;
    stance->sink_m += SINKS_M * side - HIPS_RISE_WITH_HANDS * pose->bow.z.at * pose->up.at;
    stance->steady = fmaxf(stance->steady, clampf(pose->left.at, 0, 1));
    stance->lean += pose->leans.at;
}

/* At her hands as she sets the arrow on the string, then at the target as long as she aims and
 * until the arrow has struck. */
void archery_look(Archery *archery, HeroGait *gait) {
    HeroGaze *gaze = &gait->gaze;
    const ArcheryDoes does = archery->does;
    const Vec3 head = gait->body.joint[JOINT_HEAD];
    if (gaze->is_cued) {
        return;
    }
    const bool sets = (does == ARCHERY_FETCHES && !archery->wants_fire &&
                       archery->since_s > LOOKS_AT_HANDS_S) ||
                      (does == ARCHERY_SETS && archery->since_s < LOOKS_UP_S);
    const bool aims = does >= ARCHERY_SETS && does <= ARCHERY_LOOSES;
    if (sets || aims || does == ARCHERY_KINDLES) {
        const Vec3 way = sets   ? vec3_sub(archery->bow.grip, head)
                         : aims ? archery->way
                                : vec3_sub(archery->flame, head);
        *gaze = (HeroGaze){ .is_led = true,
                            .left_rad = remainderf(atan2f(way.y, way.x) - gait->heading_rad, TAU_F),
                            .up_rad = atan2f(way.z, hypotf(way.x, way.y)) };
    } else if (archery->pose.leads_gaze) {
        *gaze = (HeroGaze){ .is_led = fabsf(gait->look_up_rad) > 0.01f };
    }
    archery->pose.leads_gaze = gaze->is_led;
}

/* Her head goes a little to her left shoulder, the hat more: its brim lets the string pass. */
static void tip_head(const Archery *archery, Skeleton *body) {
    const Vec3 turn = vec3_scale(body->head.fwd, -HEAD_TIPS_RAD * archery->pose.tips.at);
    body->head = body_axes_from(rotation_apply(turn, body->head.left),
                                rotation_apply(turn, body->head.up));
    body->joint[JOINT_HEAD] =
        vec3_add(body->joint[JOINT_NECK], vec3_scale(body->head.up, NECK_TO_HEAD_M));
}

Vec3 archery_hat_turn(const Archery *archery, const BodyAxes *head) {
    return vec3_scale(head->fwd, -HAT_TIPS_RAD * archery->pose.tips.at);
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

/* 0 .. 1 .. 0 after the string has let go: her arm was pushing against 165 N */
static float kick(const Archery *archery) {
    const float t = archery->does == ARCHERY_LOOSES ? archery->since_s / KICK_S : 0;
    return t * expf(1 - t);
}

/* how far both hands go up and down with her breath while she holds the draw */
static float breath_m(const Archery *archery) {
    const float drawn = shape_smooth(0.9f * YUMI_DRAW_M, YUMI_DRAW_M, archery->pose.string_m.at);
    return BREATHES_M * drawn * sinf(TAU_F * archery->since_s / BREATH_S);
}

/* Her left arm goes to where the bow is on her back, and with it to where it belongs. */
static void hold_bow(Archery *archery, Skeleton *body) {
    const ArcheryPose *pose = &archery->pose;
    const BodyAxes axes = upright(body);
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, SIDE_LEFT)];
    const float up = clampf(pose->up.at, 0, 1), in_hand = clampf(pose->in_hand.at, 0, 1);
    const YumiPlace back = on_her_back(body);
    const Vec3 way = archery->way, right = vec3_norm(vec3_cross(way, axes.up));
    const Vec3 over = vec3_cross(right, way);
    const float kicks = kick(archery);
    const Vec3 low_ahead = vec3_norm(body_axes_vector(&axes, (Vec3){ 1, 0.15f, -0.25f }));
    const Vec3 ahead = vec3_norm(vec3_lerp(low_ahead, way, up));
    const Vec3 stands = vec3_add(over, vec3_add(vec3_scale(right, BOW_LEANS),
                                                vec3_scale(way, KICK_NODS * kicks)));
    const Vec3 tilted = vec3_lerp(body_axes_vector(&axes, (Vec3){ 0.35f, 0, 1 }), stands, up);
    const Vec3 upwards = square_to(tilted, ahead), palm = vec3_cross(ahead, upwards);

    /* in the saddle clear of her knee and of the horse's neck */
    const Vec3 hangs = archery->rides ? (Vec3){ 0.20f, 0.34f, -0.30f } : (Vec3){ 0.14f, 0.13f, -0.46f };
    const Vec3 low = body_axes_vector(&axes, hangs);
    const Vec3 at = at_of(&pose->bow);
    const Vec3 aims = vec3_add(vec3_scale(way, at.x + KICKS_M * kicks),
                               vec3_add(vec3_scale(right, at.y),
                                        vec3_scale(over, at.z + breath_m(archery))));
    const Vec3 held = vec3_add(shoulder, vec3_lerp(low, aims, up));
    const Vec3 behind = vec3_sub(back.grip, vec3_scale(axes.fwd, -GRIP_AHEAD_M));
    const Vec3 round = vec3_scale(axes.left, ROUND_HER_M * sinf(PI_F * in_hand));
    const Vec3 low_pole = body_axes_vector(&axes, (Vec3){ -0.7f, 0.5f, -0.2f });
    /* out and down: before her breast the arms stand round, as about a barrel */
    const Vec3 out_pole = vec3_add(vec3_scale(way, 0.5f), (Vec3){ 0, 0, -0.8f });
    const Vec3 fingers = vec3_norm(vec3_lerp(vec3_scale(axes.fwd, -1), ahead, in_hand));
    skeleton_reach(body, SIDE_LEFT,
                   &(ArmGoal){ .wrist = vec3_add(vec3_lerp(behind, held, in_hand), round),
                               .fingers = fingers,
                               .pole = vec3_lerp(low_pole, out_pole, up),
                               .share = clampf(pose->left.at, 0, 1),
                               .palm = palm,
                               .cups = 0.5f,
                               .shuts = pose->shuts[SIDE_LEFT].at });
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
    const YumiPlace *bow = &archery->bow;
    const float on = clampf(pose->on_string.at, 0, 1);
    const float drawn = (archery->string_m - YUMI_BRACE_M) / (YUMI_DRAW_M - YUMI_BRACE_M);
    const Vec3 nock = yumi_nock(bow, archery->string_m);
    const Vec3 lies = vec3_add(vec3_add(bow->grip, vec3_scale(bow->up, YUMI_REST_M)),
                               vec3_scale(vec3_cross(bow->ahead, bow->up), ARROW_ASIDE_M));
    /* the way of the string's pull, the palm to her and a little down */
    const Vec3 to_her = vec3_cross(axes.up, bow->ahead);
    const Vec3 fingers =
        vec3_norm(vec3_lerp(vec3_norm(body_axes_vector(&axes, at_of(&pose->hand.fingers))),
                            bow->ahead, on));
    const Vec3 palm = square_to(
        vec3_lerp(vec3_norm(body_axes_vector(&axes, at_of(&pose->hand.palm))),
                  vec3_add(to_her, (Vec3){ 0, 0, -0.35f }), on), fingers);
    const Vec3 free = vec3_add(shoulder, body_axes_vector(&axes, at_of(&pose->hand.wrist)));
    const Vec3 on_wrist = vec3_sub(nock, to_nock(fingers, palm));
    /* the elbow goes back before the hand does, and ends behind the arrow */
    const Vec3 leads = vec3_lerp(vec3_scale(to_her, -0.5f), (Vec3){ 0, 0, 0.12f },
                                 shape_smooth(0, 0.4f, drawn));
    const Vec3 elbow = vec3_lerp(vec3_norm(body_axes_vector(&axes, at_of(&pose->hand.elbow))),
                                 vec3_sub(leads, bow->ahead), on);
    skeleton_reach(body, SIDE_RIGHT,
                   &(ArmGoal){ .wrist = vec3_lerp(free, on_wrist, on),
                               .fingers = fingers,
                               .pole = elbow,
                               .share = clampf(pose->right.at, 0, 1),
                               .palm = palm,
                               .cups = 0.3f,
                               .shuts = 0.9f * pose->shuts[SIDE_RIGHT].at });
    if (archery->does == ARCHERY_PULLS && !archery->has_arrow) {
        return; /* the arrow is still where it sticks */
    }
    const Vec3 hand =
        vec3_add(body->joint[joint_of(JOINT_WRIST, SIDE_RIGHT)], to_nock(fingers, palm));
    const Vec3 held = vec3_norm(body_axes_vector(&axes, at_of(&pose->hand.arrow)));
    /* let go of, it stays on the string, wherever her fingers are */
    const float rests = archery->does == ARCHERY_LOOSES ? 1 : on;
    archery->nock = vec3_lerp(hand, nock, rests);
    archery->arrow_way = vec3_norm(vec3_lerp(held, vec3_norm(vec3_sub(lies, nock)), rests));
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
    tip_head(archery, body);
    hold_bow(archery, body);
    hold_string(archery, body);
    return clampf(archery->pose.left.at, 0, 1);
}
