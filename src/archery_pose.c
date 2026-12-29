#include "archery.h"

#include "archery_hand.h"
#include "hero_shape.h"
#include "rotation.h"

#define HIPS_SIDE_RAD 0.35f
#define FEET_APART_M 0.42f /* the left one towards the target */
#define SINKS_M 0.045f
#define HIPS_RISE_WITH_HANDS 0.10f /* so much of the way of her hands */
#define TREMBLES_M 0.0025f /* the string at full draw */
#define BREATHES_M 0.006f  /* and both hands */
#define BREATH_S 2.4f

/* the grip in her left hand: along it from the wrist, and out of the palm */
#define GRIP_AHEAD_M 0.070f
#define GRIP_OFF_PALM_M 0.030f

#define ON_BACK_TILT 0.16f
#define ROUND_HER_M 0.20f    /* the bow comes round her side from her back, not through her */
#define BOW_LEANS 0.36f      /* tangent: its upper end away from her hat, */
#define BOW_LEANS_DRAWN 0.07f /* and less when the string would go through her breast below */
#define ARROW_ASIDE_M 0.017f /* it lies beside the wood */
#define KICKS_M 0.045f /* the bow hand, as the pull of the string is gone */
#define KICK_NODS 0.16f /* tangent: and the upper end of the bow goes ahead */
#define KICK_S 0.075f
#define HUM_M 0.012f
#define HUM_HZ 23.0f
#define HUM_S 0.13f
#define HEAD_TIPS_RAD 0.16f
#define HAT_TIPS_RAD 0.53f     /* and besides on her head */
#define LOOKS_AT_HANDS_S 0.45f /* of ARCHERY_FETCHES */
#define LOOKS_UP_S 0.10f       /* of ARCHERY_SETS */

static Vec3 at_of(const Glide3 *glide) {
    return (Vec3){ glide->x.at, glide->y.at, glide->z.at };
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
    const float drawn = (pose->string_m.at - YUMI_BRACE_M) / (YUMI_DRAW_M - YUMI_BRACE_M);
    const float leans = lerpf(BOW_LEANS, BOW_LEANS_DRAWN, drawn);
    const Vec3 low_ahead = vec3_norm(body_axes_vector(&axes, (Vec3){ 1, 0.15f, -0.25f }));
    const Vec3 ahead = vec3_norm(vec3_lerp(low_ahead, way, up));
    const Vec3 stands = vec3_add(over, vec3_add(vec3_scale(right, leans),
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
