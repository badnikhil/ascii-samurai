#include "hero_seiza.h"

#include "clip_actor.h"
#include "fnv.h"
#include "hero_hat.h"
#include "hero_shape.h"
#include "hero_sword_arms.h"
#include "hero_sword_axes.h"

#define DOWN_S 3.8f
#define UP_S 3.5f
/* Shares of the way down. She goes down on one knee as recorded, then back on her heels; the sword
 * is in her right hand meanwhile, and when it lies there the left one takes off the hat. */
#define KNEES_BY 0.42f
#define SITS_FROM 0.36f
#define SITS_BY 0.62f
#define LEAVES_STANDING_BY 0.24f
static const Grasp SWORD_GRASP = { 0, 0.10f, 0.64f, 0.76f };
static const Grasp HAT_GRASP = { 0.57f, 0.72f, 0.94f, 1 };
/* Her left hand leaves the hilt first and comes back to it last: the sheath has to pass between that
 * arm and her thigh. */
#define OFF_HILT_BY 0.09f
#define KNEES_HELD_FROM 0.37f
/* the clip, s: down on the knee until then; she sets out to rise, and stands */
#define CLIP_KNEELS_S 1.8f
#define CLIP_RISES_S 4.0f
#define CLIP_STANDS_S 5.45f
#define KNEELS_AHEAD_M 0.10f /* her hips on one knee, of where they are on her heels */
/* She holds the hat by its rim: her fingers from outside under it, so deep, the thumb on top. They
 * bend up along its slope, the palm is flatter. What hangs from one hand is low on its far side. */
#define UNDER_RIM_M 0.095f
#define RIM_OVER_PALM_M 0.016f
#define PALM_SLOPE_RAD 0.10f
#define HAT_HANGS 0.55f /* tangent, halfway */
/* the side that she holds, against the way she faces: on her head, and as it lies at her left */
#define HOLDS_WORN_RAD 1.30f
#define HOLDS_LYING_RAD (-1.20f)
#define HAT_LIFTS_M 0.12f   /* before it goes aside: clear of her hair */
#define HAT_LIES_M { 0.16f, 0.50f, -0.022f } /* ahead, to the left, over the floor */
#define GRIP_M 0.055f /* behind the guard */
#define PALM_M (0.5f * HAND_M)
#define SWORD_BACK_M 0.24f /* farther back than by the river: the hilt lay over the fire */
#define SHEATH_M 0.73f
#define END_OFF_FLOOR_M 0.02f
/* Her fingers go over the hilt as over a stick that lies there, not as for a cut: so far round it
 * from the edge, all the time that she carries it. */
#define CARRIES_RAD (91 * SHAPE_RAD)
#define CLOTH_EASE_S 0.45f
#define LOOKS_DOWN_RAD 0.16f /* into the fire */

static void place_sword(const HeroSeiza *seiza, const SeizaHer *her);
static Vec3 off_the_floor(Vec3 to_end, float mouth_up_m);
static void take_sword(const HeroSeiza *seiza, const SeizaHer *her);
static void take_hat(const HeroSeiza *seiza, const SeizaHer *her);
static Vec3 reach_for(Skeleton *body, int32_t side, Vec3 thing, Vec3 looks_at, float share,
                      bool trunk_stays);
static Skeleton off_her_heels(const HeroSeiza *seiza, const SeizaHer *her, const Skeleton *stands);
static void carry_hat(const HeroSeiza *seiza, const SeizaHer *her);
static Vec3 hat_held_side(const SeizaHer *her);
static ArmGoal hat_held(const SeizaHer *her);

void hero_seiza_down(HeroSeiza *seiza, HeroSit *sit, Vec3 at, float heading_rad, bool has_hat) {
    *seiza = (HeroSeiza){ .is_on = true, .has_hat = has_hat };
    hero_sit_down(sit, at, heading_rad);
    sit->sits = false;
    sit->laid.guard = vec3_sub(sit->laid.guard, (Vec3){ SWORD_BACK_M * cosf(heading_rad),
                                                        SWORD_BACK_M * sinf(heading_rad), 0 });
    sit->eyes_open = sit->eyes_to = 1;
    hero_sit_bow(sit, LOOKS_DOWN_RAD, DOWN_S);
}

void hero_seiza_rise(HeroSeiza *seiza) {
    seiza->goes_up = true;
}

bool hero_seiza_is_settled(const HeroSeiza *seiza) {
    return seiza->is_on && !seiza->goes_up && seiza->down >= 1;
}

void hero_seiza_step(HeroSeiza *seiza, const SeizaHer *her, float dt_s) {
    if (!seiza->is_on) {
        return;
    }
    const Skeleton stands = *her->body;
    if (seiza->down == 0) {
        const Sheath worn = her->sword->sheath;
        const BodyAxes *hips = &stands.pelvis;
        seiza->worn_mouth = against(hips, vec3_sub(worn.mouth, stands.joint[JOINT_PELVIS]));
        seiza->worn_way = against(hips, worn.to_tip);
    }
    seiza->down =
        clampf(seiza->down + (seiza->goes_up ? -dt_s / UP_S : dt_s / DOWN_S), 0, 1);
    Skeleton sat = stands;
    her->sit->sits = true;
    hero_sit_step(her->sit, &sat, her->thrown, dt_s);
    const float body = clampf((seiza->down - SITS_FROM) / (SITS_BY - SITS_FROM), 0, 1);
    const float share = 1 - expf(-dt_s / CLOTH_EASE_S);
    if (seiza->goes_up) {
        hero_cloth_stand_up(her->outfit, seiza->down <= 0 ? 1 : share * (1 - body));
    } else if (body > 0) {
        hero_cloth_sit_down(her->outfit, body >= 1 ? 1 : share * body, her->sit->at.z);
    }
    if (seiza->down <= 0) { /* she is up: from now on her gait has her */
        *seiza = (HeroSeiza){ 0 };
        *her->sit = (HeroSit){ 0 };
        her->sword->grip_rad = CUTS_GRIP_RAD;
        return;
    }
    const Skeleton up = off_her_heels(seiza, her, &stands);
    *her->body = sat;
    skeleton_come_from(her->body, &up, shape_smooth(0, 1, body));
    her->sit->sits = seiza->down >= SWORD_GRASP.lets_go;
    her->sit->hands_left = shape_smooth(KNEES_HELD_FROM, SWORD_GRASP.lets_go, seiza->down);
    place_sword(seiza, her);
    take_sword(seiza, her);
    carry_hat(seiza, her);
    take_hat(seiza, her);
}

/* on her feet, and from there down on one knee: a clip played on, or its other half backwards */
static Skeleton off_her_heels(const HeroSeiza *seiza, const SeizaHer *her, const Skeleton *stands) {
    if (!her->recorded) {
        return *stands;
    }
    const HeroSit *sit = her->sit;
    const Vec2 ahead = { cosf(sit->heading_rad), sinf(sit->heading_rad) };
    const Vec2 at = vec2_add((Vec2){ sit->at.x, sit->at.y }, vec2_scale(ahead, KNEELS_AHEAD_M));
    const float down = clampf(seiza->down / KNEES_BY, 0, 1);
    ClipActor she;
    clip_actor_begin(&she, &HER_BUILD, &her->recorded->kneel, CLIP_KNEELS_S, at, sit->heading_rad);
    she.now.time_s = seiza->goes_up ? lerpf(CLIP_STANDS_S, CLIP_RISES_S, down)
                                    : lerpf(0, CLIP_KNEELS_S, down);
    Skeleton kneels = *stands;
    KatanaPose none;
    clip_actor_pose(&she, her->terrain, &kneels, &none);
    const float floor_m = sit->at.z - terrain_height(her->terrain, at.x, at.y);
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        kneels.joint[i].z += floor_m;
    }
    skeleton_come_from(&kneels, stands, shape_smooth(0, LEAVES_STANDING_BY, seiza->down));
    return kneels;
}

/* straight up off her hair, aside, and down to the floor */
static void carry_hat(const HeroSeiza *seiza, const SeizaHer *her) {
    HeroSit *sit = her->sit;
    const Vec3 head = her->body->joint[JOINT_HEAD], lies = HAT_LIES_M;
    const Vec3 was = sit->hat;
    sit->hat_off_prev = sit->hat_off;
    sit->hat_off = seiza->has_hat ? grasp_carried(&HAT_GRASP, seiza->down) : 0;
    const float aside = sit->hat_off, stays = 1 - aside, sinks = aside * aside;
    const float lifts = 6.75f * aside * stays * stays; /* at the most 1 */
    const Vec2 there = vec2_add((Vec2){ sit->at.x, sit->at.y },
                                vec2_rot((Vec2){ lies.x, lies.y }, sit->heading_rad));
    sit->hat = (Vec3){ lerpf(head.x, there.x, aside), lerpf(head.y, there.y, aside),
                       lerpf(head.z, sit->at.z + lies.z, sinks) + HAT_LIFTS_M * lifts };
    sit->hat_up_prev = sit->hat_up;
    sit->hat_up = vec3_sub((Vec3){ 0, 0, 1 },
                           vec3_scale(hat_held_side(her), HAT_HANGS * 4 * aside * stays));
    sit->hat_prev = seiza->has_hat && sit->hat_off_prev > 0 ? was : sit->hat;
}

/* from its middle to her left hand, level */
static Vec3 hat_held_side(const SeizaHer *her) {
    const HeroSit *sit = her->sit;
    const float side_rad =
        sit->heading_rad + lerpf(HOLDS_WORN_RAD, HOLDS_LYING_RAD, shape_smooth(0, 1, sit->hat_off));
    return (Vec3){ cosf(side_rad), sinf(side_rad), 0 };
}

static ArmGoal hat_held(const SeizaHer *her) {
    const Skeleton *body = her->body;
    const FormFrame skull = { body->joint[JOINT_HEAD], body->head, { 0, 0, 0 } };
    const FormFrame hat = hero_hat_frame(&skull, her->sit, 0);
    const Vec3 up = hat.axes.up, side = hat_held_side(her);
    const Vec3 out = vec3_norm(vec3_sub(side, vec3_scale(up, vec3_dot(side, up))));
    const float c = cosf(PALM_SLOPE_RAD), s = sinf(PALM_SLOPE_RAD);
    const Vec3 fingers = vec3_sub(vec3_scale(up, s), vec3_scale(out, c));
    const Vec3 palm = vec3_add(vec3_scale(up, c), vec3_scale(out, s));
    const Vec3 rim = vec3_add(hat.at, vec3_add(vec3_scale(out, HAT_RADIUS_M),
                                               vec3_scale(up, HAT_APEX_M - HAT_DEEP_M)));
    const Vec3 wrist = vec3_sub(vec3_sub(rim, vec3_scale(fingers, HAND_M - UNDER_RIM_M)),
                                vec3_scale(palm, RIM_OVER_PALM_M));
    return (ArmGoal){ .wrist = wrist,
                      .fingers = fingers,
                      .palm = palm,
                      .pole = body_axes_vector(&body->chest, (Vec3){ 0.3f, 0.8f, -0.6f }) };
}

/* Out of her sash along itself, its end down past the outside of her left thigh, inside of the arm
 * that hangs there, past before her knees, to the floor at her right: from the pelvis, (forward,
 * left, up). It begins as she wears it and ends as it is laid. */
#define SWORD_KEYS 7
static const struct {
    Vec3 mouth, way, edge;
} CARRIED[SWORD_KEYS - 2] = {
    { { 0.32f, 0.13f, 0.34f }, { -0.66f, 0.17f, -0.73f }, { -0.60f, 0.20f, 0.72f } },
    { { 0.40f, 0.14f, 0.40f }, { -0.20f, 0.12f, -0.97f }, { -0.85f, 0.30f, 0.20f } },
    { { 0.44f, -0.12f, 0.26f }, { 0.05f, 0, -1 }, { -0.50f, 0.80f, 0 } },
    { { 0.28f, -0.36f, 0.02f }, { -0.50f, -0.60f, -0.40f }, { 0, 1, -0.2f } },
    { { 0.14f, -0.44f, -0.16f }, { -0.92f, -0.35f, -0.10f }, { 0, 1, 0 } },
};

static void place_sword(const HeroSeiza *seiza, const SeizaHer *her) {
    HeroSword *sword = her->sword;
    const BodyAxes *pelvis = &her->body->pelvis;
    const Vec3 hips = her->body->joint[JOINT_PELVIS];
    const KatanaPose *laid = &her->sit->laid;
    Vec3 mouth[SWORD_KEYS], way[SWORD_KEYS], edge[SWORD_KEYS];
    mouth[0] = vec3_add(hips, body_axes_vector(pelvis, seiza->worn_mouth));
    way[0] = body_axes_vector(pelvis, seiza->worn_way);
    edge[0] = (Vec3){ 0, 0, 1 };
    for (int32_t i = 1; i < SWORD_KEYS - 1; i++) {
        mouth[i] = vec3_add(hips, body_axes_vector(pelvis, CARRIED[i - 1].mouth));
        way[i] = body_axes_vector(pelvis, CARRIED[i - 1].way);
        edge[i] = body_axes_vector(pelvis, CARRIED[i - 1].edge);
    }
    mouth[SWORD_KEYS - 1] = laid->guard;
    way[SWORD_KEYS - 1] = laid->axes.fwd;
    edge[SWORD_KEYS - 1] = laid->axes.up;
    const float carried = grasp_carried(&SWORD_GRASP, seiza->down);
    const Vec3 at = shape_way(mouth, SWORD_KEYS, carried);
    const Vec3 to_end = off_the_floor(vec3_norm(shape_way(way, SWORD_KEYS, carried)),
                                      at.z - her->sit->at.z - END_OFF_FLOOR_M);
    sword->sheath = (Sheath){ at, to_end };
    sword->axes = axes_along(to_end, vec3_norm(shape_way(edge, SWORD_KEYS, carried)));
    sword->grip_rad = CARRIES_RAD;
    sword->channel[SWORD_RIGHT] = grasp_hand(&SWORD_GRASP, seiza->down);
    sword->rate[SWORD_RIGHT] = 0;
}

/* the sheath with its mouth so high over the floor: its end slides on it, not through it */
static Vec3 off_the_floor(Vec3 to_end, float mouth_up_m) {
    const float down = fminf(-to_end.z, fmaxf(mouth_up_m, 0) / SHEATH_M);
    const float level = hypotf(to_end.x, to_end.y);
    const float longer = sqrtf(1 - down * down) / fmaxf(level, 1e-3f);
    return vec3_norm((Vec3){ to_end.x * longer, to_end.y * longer, -down });
}

/* The right hand has the hilt, and what it cannot reach the sword does not either. */
static void take_sword(const HeroSeiza *seiza, const SeizaHer *her) {
    HeroSword *sword = her->sword;
    const Vec3 way = sword->axes.fwd, beside = vec3_scale(her->body->chest.left, -1);
    const Vec3 hilt = vec3_sub(sword->sheath.mouth, vec3_scale(way, GRIP_M));
    const float has = grasp_hand(&SWORD_GRASP, seiza->down);
    const Vec3 off = reach_for(her->body, SIDE_RIGHT, hilt, vec3_add(hilt, beside), has, false);
    const bool is_carried = seiza->down < SWORD_GRASP.lets_go && has >= 1;
    sword->sheath.mouth = vec3_add(sword->sheath.mouth, vec3_scale(off, is_carried));
    sword->sweep.base = sword->sheath.mouth;
    sword->sweep.tip = vec3_add(sword->sweep.base, vec3_scale(way, BLADE_M));
    her->sit->hand[SIDE_RIGHT].grips = has;

    const float at_hilt = shape_smooth(OFF_HILT_BY, 0, seiza->down);
    sword->left_busy = 1 - at_hilt;
    reach_for(her->body, SIDE_LEFT,
              vec3_sub(sword->sheath.mouth, vec3_scale(way, HAND_RESTS_UP_M)),
              her->body->joint[JOINT_PELVIS], at_hilt, true);
}

/* Her left hand has the rim between thumb and fingers. */
static void take_hat(const HeroSeiza *seiza, const SeizaHer *her) {
    HeroSit *sit = her->sit;
    const float has = seiza->has_hat ? grasp_hand(&HAT_GRASP, seiza->down) : 0;
    if (has <= 0) {
        return;
    }
    ArmGoal goal = hat_held(her);
    goal.share = has;
    goal.trunk_stays = seiza->down < SWORD_GRASP.has_left;
    const Vec3 off = skeleton_reach(her->body, SIDE_LEFT, &goal);
    if (sit->hat_off > 0 && sit->hat_off < 1) {
        sit->hat = vec3_add(sit->hat, off);
    }
    SitHand *hand = &sit->hand[SIDE_LEFT];
    hand->axes =
        body_axes_from(vec3_lerp(hand->axes.left, vec3_cross(goal.palm, goal.fingers), has),
                       vec3_lerp(hand->axes.up, goal.palm, has));
    hand->cups = 0;
}

/* the middle of her fist to `thing`, her palm to `looks_at`; returns how far beside it is */
static Vec3 reach_for(Skeleton *body, int32_t side, Vec3 thing, Vec3 looks_at, float share,
                      bool trunk_stays) {
    static const Vec3 BENDS[SIDE_COUNT] = { { 0.1f, 0.8f, -0.6f }, { -0.3f, -0.6f, -0.6f } };
    if (share <= 0) {
        return (Vec3){ 0, 0, 0 };
    }
    const Vec3 way = vec3_norm(vec3_sub(thing, body->joint[joint_of(JOINT_SHOULDER, side)]));
    const Vec3 looks = vec3_sub(looks_at, thing);
    return skeleton_reach(
        body, side,
        &(ArmGoal){ .wrist = vec3_sub(thing, vec3_scale(way, PALM_M)),
                    .fingers = way,
                    .pole = body_axes_vector(&body->chest, BENDS[side]),
                    .share = share,
                    .palm = vec3_norm(vec3_sub(looks, vec3_scale(way, vec3_dot(looks, way)))),
                    .cups = 1,
                    .trunk_stays = trunk_stays });
}

/* her joints are in the hash of the gait */
uint32_t hero_seiza_hash(const HeroSeiza *seiza) {
    const uint8_t flags = (uint8_t)(seiza->is_on | seiza->goes_up << 1);
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, &flags, sizeof flags), &seiza->down,
                       sizeof seiza->down);
}
