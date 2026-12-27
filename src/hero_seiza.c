#include "hero_seiza.h"

#include "clip_actor.h"
#include "fnv.h"
#include "hero_shape.h"
#include "hero_sword_axes.h"

#define DOWN_S 3.2f
#define UP_S 2.6f
/* Shares of the way down. She goes down on one knee as recorded, then back on her heels; the sword
 * is in her right hand meanwhile, and when it lies there the left one takes off the hat. */
#define KNEES_BY 0.56f
#define SITS_FROM 0.50f
#define SITS_BY 0.82f
#define LEAVES_STANDING_BY 0.32f
#define GRASPS_BY 0.14f
#define SWORD_FROM 0.16f
#define SWORD_TO 0.74f /* it lies on the floor, and her hand lets go of it */
#define HAT_FROM 0.52f /* her hand is at its rim */
#define HAT_TO 0.90f
#define HAT_HAND_FROM 0.34f
/* the clip, s: down on the knee until then; she sets out to rise, and stands */
#define CLIP_KNEELS_S 1.8f
#define CLIP_RISES_S 4.0f
#define CLIP_STANDS_S 5.45f
#define KNEELS_AHEAD_M 0.10f /* her hips on one knee, of where they are on her heels */
#define HAT_RIM_M 0.235f    /* where she holds it */
#define HAT_RIM_UP_M 0.034f /* over the middle of her skull */
#define HAT_LIFTS_M 0.15f   /* before it goes aside: clear of her hair */
#define HAT_LIES_M { 0.16f, 0.50f, -0.022f } /* ahead, to the left, over the floor */
#define GRIP_M 0.055f /* behind the guard */
#define PALM_M (0.5f * HAND_M)
#define SWORD_BACK_M 0.24f /* farther back than by the river: the hilt lay over the fire */
#define CLEARS_HER_M 0.20f /* the sheath, round before her */
#define CLOTH_EASE_S 0.45f
#define LOOKS_DOWN_RAD 0.16f /* into the fire */

static void place_sword(const HeroSeiza *seiza, const SeizaHer *her);
static void take_things(const HeroSeiza *seiza, const SeizaHer *her);
static Skeleton off_her_heels(const HeroSeiza *seiza, const SeizaHer *her, const Skeleton *stands);
static void carry_hat(const HeroSeiza *seiza, const SeizaHer *her);
static Vec3 hat_rim(const HeroSeiza *seiza, const SeizaHer *her);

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
        return;
    }
    const Skeleton up = off_her_heels(seiza, her, &stands);
    *her->body = sat;
    skeleton_come_from(her->body, &up, shape_smooth(0, 1, body));
    her->sit->sits = seiza->down >= SWORD_TO;
    her->sit->hands_left = shape_smooth(SWORD_FROM, SWORD_TO, seiza->down);
    if (!her->sit->sits) {
        place_sword(seiza, her);
    }
    carry_hat(seiza, her);
    take_things(seiza, her);
    her->sword->left_busy = shape_smooth(0, GRASPS_BY, seiza->down);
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
    sit->hat_off = seiza->has_hat ? shape_smooth(HAT_FROM, HAT_TO, seiza->down) : 0;
    const float aside = shape_smooth(0.08f, 0.75f, sit->hat_off),
                sinks = shape_smooth(0.25f, 1, sit->hat_off),
                lifts = shape_smooth(0, 0.25f, sit->hat_off) * (1 - sinks);
    const Vec2 there = vec2_add((Vec2){ sit->at.x, sit->at.y },
                                vec2_rot((Vec2){ lies.x, lies.y }, sit->heading_rad));
    sit->hat = (Vec3){ lerpf(head.x, there.x, aside), lerpf(head.y, there.y, aside),
                       lerpf(head.z, sit->at.z + lies.z, sinks) + HAT_LIFTS_M * lifts };
    sit->hat_prev = seiza->has_hat && sit->hat_off_prev > 0 ? was : sit->hat;
}

/* where her left hand holds it: ahead of her while on her head, on the way down the near side */
static Vec3 hat_rim(const HeroSeiza *seiza, const SeizaHer *her) {
    const float off = seiza->down < HAT_FROM ? 0 : her->sit->hat_off;
    const Vec3 way = vec3_lerp((Vec3){ 0.75f, 0.66f, 0 }, (Vec3){ 0.8f, -0.6f, 0 }, off);
    const Vec3 out = vec3_norm(body_axes_vector(&her->body->chest, way));
    return vec3_add(her->sit->hat,
                    (Vec3){ HAT_RIM_M * out.x, HAT_RIM_M * out.y, HAT_RIM_UP_M });
}

/* out of her sash, round before her, to the floor at her right */
static void place_sword(const HeroSeiza *seiza, const SeizaHer *her) {
    HeroSword *sword = her->sword;
    const Vec3 hips = her->body->joint[JOINT_PELVIS];
    const BodyAxes *pelvis = &her->body->pelvis;
    const KatanaPose *laid = &her->sit->laid;
    const float share = shape_smooth(SWORD_FROM, SWORD_TO, seiza->down);
    const Vec3 worn = vec3_add(hips, body_axes_vector(pelvis, seiza->worn_mouth));
    /* first upright before her, then down: straight on it would go through her */
    const Vec3 up = { 0, 0, 1 }, before = vec3_scale(pelvis->fwd, CLEARS_HER_M);
    const float arc = sinf(PI_F * share);
    const Vec3 mouth =
        vec3_add(vec3_lerp(worn, laid->guard, share), vec3_scale(before, arc));
    const Vec3 way =
        vec3_norm(vec3_add(vec3_lerp(body_axes_vector(pelvis, seiza->worn_way), laid->axes.fwd,
                                     share),
                           vec3_scale(vec3_add(pelvis->fwd, vec3_scale(up, -0.6f)), 0.5f * arc)));
    const Vec3 edge = vec3_norm(vec3_lerp(up, laid->axes.up, share));
    sword->sheath = (Sheath){ mouth, way };
    sword->axes = axes_along(way, edge);
    sword->sweep.base = mouth;
    sword->sweep.tip = vec3_add(mouth, vec3_scale(way, BLADE_M));
    sword->channel[SWORD_RIGHT] = shape_smooth(0, GRASPS_BY, seiza->down);
    sword->rate[SWORD_RIGHT] = 0;
}

/* On the way her right hand has the hilt and the left one the hat. */
static void take_things(const HeroSeiza *seiza, const SeizaHer *her) {
    Skeleton *body = her->body;
    const float down = seiza->down;
    const KatanaPose *laid = &her->sit->laid;
    const bool lies = her->sit->sits;
    const Vec3 guard = lies ? laid->guard : her->sword->sweep.base;
    const Vec3 along = lies ? laid->axes.fwd : her->sword->axes.fwd;
    const Vec3 holds[SIDE_COUNT] = { hat_rim(seiza, her),
                                     vec3_sub(guard, vec3_scale(along, GRIP_M)) };
    const float has[SIDE_COUNT] = {
        seiza->has_hat
            ? shape_smooth(HAT_HAND_FROM, HAT_FROM, down) * (1 - shape_smooth(HAT_TO, 1, down))
            : 0,
        shape_smooth(0, GRASPS_BY, down) * (1 - shape_smooth(SWORD_TO, SITS_BY + 0.1f, down))
    };
    static const float HOLDS_AT_M[SIDE_COUNT] = { 0.9f * HAND_M, PALM_M }; /* from the wrist */
    static const Vec3 BENDS[SIDE_COUNT] = { { 0.1f, 0.8f, -0.6f }, { -0.3f, -0.6f, -0.6f } };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 way =
            vec3_norm(vec3_sub(holds[side], body->joint[joint_of(JOINT_SHOULDER, side)]));
        const Vec3 wrist = vec3_sub(holds[side], vec3_scale(way, HOLDS_AT_M[side]));
        const ArmGoal on_thing = { .wrist = wrist,
                                   .fingers = way,
                                   .pole = body_axes_vector(&body->chest, BENDS[side]),
                                   .share = has[side] };
        skeleton_reach(body, side, &on_thing);
        her->sit->hand[side].grips = has[side];
    }
}

/* her joints are in the hash of the gait */
uint32_t hero_seiza_hash(const HeroSeiza *seiza) {
    const uint8_t flags = (uint8_t)(seiza->is_on | seiza->goes_up << 1);
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, &flags, sizeof flags), &seiza->down,
                       sizeof seiza->down);
}
