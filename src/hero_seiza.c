#include "hero_seiza.h"

#include "duel_opening.h"
#include "fnv.h"
#include "hero_shape.h"
#include "hero_sword_axes.h"

#define DOWN_S 2.6f
#define UP_S 2.3f
/* shares of the way down: her hand on the hilt, her body, the sword, and her hands to her thighs */
#define GRASPS_BY 0.16f
#define BODY_FROM 0.10f
#define BODY_TO 0.80f
#define SWORD_FROM 0.16f
#define SWORD_TO 0.80f /* it lies on the floor, and her hand lets go of it */
#define HANDS_REST_BY 1.0f
#define GRIP_M 0.055f /* behind the guard */
#define PALM_M (0.5f * HAND_M)
#define CLEARS_HER_M 0.20f /* the sheath, round before her */
#define CLOTH_EASE_S 0.45f
#define LOOKS_DOWN_RAD 0.16f /* into the fire */
#define ARM_REACH_M (0.995f * (UPPER_ARM_M + FOREARM_M))

static void place_sword(const HeroSeiza *seiza, const SeizaHer *her);
static void place_arms(const HeroSeiza *seiza, const SeizaHer *her, const Skeleton *stands,
                       const Skeleton *sat);
static void reach(Skeleton *body, int32_t side, Vec3 wrist, Vec3 fingers, Vec3 pole);

void hero_seiza_down(HeroSeiza *seiza, HeroSit *sit, Vec3 at, float heading_rad) {
    *seiza = (HeroSeiza){ .is_on = true };
    hero_sit_down(sit, at, heading_rad);
    sit->sits = false;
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
    const float body = clampf((seiza->down - BODY_FROM) / (BODY_TO - BODY_FROM), 0, 1);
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
    duel_opening_body_between(&sat, &stands, 1 - body, her->body);
    her->sit->sits = seiza->down >= SWORD_TO;
    her->sit->hands_left = shape_smooth(SWORD_FROM, SWORD_TO, seiza->down);
    if (!her->sit->sits) {
        place_sword(seiza, her);
    }
    place_arms(seiza, her, &stands, &sat);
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

/* The left one from where it hung to her thigh. The right one has the hilt on the way between. */
static void place_arms(const HeroSeiza *seiza, const SeizaHer *her, const Skeleton *stands,
                       const Skeleton *sat) {
    Skeleton *body = her->body;
    const float rests = shape_smooth(BODY_FROM, BODY_TO, seiza->down);
    const float grasps = shape_smooth(0, GRASPS_BY, seiza->down) *
                         (1 - shape_smooth(SWORD_TO, HANDS_REST_BY, seiza->down));
    const KatanaPose *laid = &her->sit->laid;
    const bool lies = her->sit->sits;
    const Vec3 guard = lies ? laid->guard : her->sword->sweep.base;
    const Vec3 along = lies ? laid->axes.fwd : her->sword->axes.fwd;
    const Vec3 fist = vec3_sub(guard, vec3_scale(along, GRIP_M));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Joint wrist = joint_of(JOINT_WRIST, side), hand = joint_of(JOINT_HAND, side),
                    elbow = joint_of(JOINT_ELBOW, side), shoulder = joint_of(JOINT_SHOULDER, side);
        const Skeleton *of[2] = { stands, sat };
        Vec3 at[2], tip[2], bend[2]; /* against the chest of each */
        for (int32_t i = 0; i < 2; i++) {
            const Vec3 *joint = of[i]->joint;
            const BodyAxes *chest = &of[i]->chest;
            at[i] = against(chest, vec3_sub(joint[wrist], joint[shoulder]));
            tip[i] = against(chest, vec3_sub(joint[hand], joint[wrist]));
            bend[i] = against(chest, vec3_sub(joint[elbow], joint[shoulder]));
        }
        const BodyAxes *chest = &body->chest;
        const Vec3 from = body->joint[shoulder];
        Vec3 to = vec3_add(from, body_axes_vector(chest, vec3_lerp(at[0], at[1], rests)));
        Vec3 fingers = vec3_norm(body_axes_vector(chest, vec3_lerp(tip[0], tip[1], rests)));
        Vec3 pole = body_axes_vector(chest, vec3_lerp(bend[0], bend[1], rests));
        if (side == SIDE_RIGHT && grasps > 0) {
            const Vec3 arm = vec3_norm(vec3_sub(fist, from));
            to = vec3_lerp(to, vec3_sub(fist, vec3_scale(arm, PALM_M)), grasps);
            fingers = vec3_norm(vec3_lerp(fingers, arm, grasps));
            pole = vec3_lerp(pole, body_axes_vector(chest, (Vec3){ -0.3f, -0.6f, -0.6f }), grasps);
        }
        reach(body, side, to, fingers, pole);
    }
}

static void reach(Skeleton *body, int32_t side, Vec3 wrist, Vec3 fingers, Vec3 pole) {
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, side)];
    const Vec3 way = vec3_sub(wrist, shoulder);
    const float far_m = vec3_len(way);
    if (far_m > ARM_REACH_M) {
        wrist = vec3_add(shoulder, vec3_scale(way, ARM_REACH_M / far_m));
    }
    body->joint[joint_of(JOINT_ELBOW, side)] =
        limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, pole);
    body->joint[joint_of(JOINT_WRIST, side)] = wrist;
    body->joint[joint_of(JOINT_HAND, side)] = vec3_add(wrist, vec3_scale(fingers, HAND_M));
}

/* her joints are in the hash of the gait */
uint32_t hero_seiza_hash(const HeroSeiza *seiza) {
    const uint8_t flags = (uint8_t)(seiza->is_on | seiza->goes_up << 1);
    return fnv1a_bytes(fnv1a_bytes(FNV1A_OFFSET_BASIS, &flags, sizeof flags), &seiza->down,
                       sizeof seiza->down);
}
