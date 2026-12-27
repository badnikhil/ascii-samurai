#include "hero_mesh.h"

#include "clock.h"
#include "hero_drape.h"
#include "hero_dress.h"
#include "hero_foot.h"
#include "hero_hand.h"
#include "hero_hat.h"
#include "hero_head.h"
#include "hero_katana.h"
#include "hero_scarf.h"
#include "hero_shape.h"
#include "rotation.h"

#define KNEES_IN 0.70f /* of the way to the line from hip to ankle */
#define KNEES_BACK_BY 0.25f
#define SHEATH_GRIP_M 0.03f /* down the sheath from its mouth */
/* Her hands hang beside the hakama, not in it: this far from the middle of her hips at least, while
 * they are lower than her sash and beside her. */
#define HAND_ASIDE_M 0.245f
#define HAND_LOW_M 0.12f
#define HAND_BESIDE_M 0.26f
/* the middle of her arm in its sleeve passes the sword at this distance */
#define ARM_OFF_SWORD_M 0.048f
#define ARM_LEAST_M 0.12f
#define ARM_OUT_MAX_RAD 0.6f
#define ARM_LOOKS 4
#define OTHER_HAND_LATER_S 1.7f
#define LOOSE_LAG 0.45f /* the strands at her temples follow the head by so much less */

static BodyPose knees_drawn_in(const BodyPose *pose, float seated);
static void cut_all(void);
static TrunkFrames trunk_frames(const BodyPose *pose);
static BodyAxes loose_axes(const TrunkFrames *trunk);
static void hold_arms_off(BodyPose *pose, const HeroFigure *her, const KatanaPlace *katana,
                          float alpha);
static void turn_arm(BodyPose *pose, int32_t side, Vec3 turn);
static void hold_arm_off_sword(BodyPose *pose, const KatanaPlace *katana, float free);
static HandPose hand_pose(const HeroFigure *her, const BodyPose *pose, int32_t side, float alpha);
static HandLaid hand_laid(const Skeleton *body, Vec3 fingers, int32_t side, float alpha);

/* Which order the parts come in is their number for good: cut_all and this go through them alike.
 */
void hero_mesh_add(SolidMesh *mesh, const HeroFigure *her, Vec3 origin, float alpha,
                   FormBones *bones, SleeveMemory *sleeves) {
    if (!forms_are_cut()) {
        cut_all();
    }
    BodyPose pose = body_pose_at(&her->gait->body, alpha);
    const Vec3 left_was = pose.joint[JOINT_WRIST + SIDE_LEFT];
    const Vec3 right_was = pose.joint[JOINT_WRIST + SIDE_RIGHT];
    const bool sits = her->sit && her->sit->sits;
    const KatanaPlace katana = sits ? hero_katana_laid(&her->sit->laid) /* it lies beside her */
                                    : hero_katana_at(her->sword, &pose, alpha);
    pose = hero_mesh_pose(her, alpha);
    const TrunkFrames trunk = trunk_frames(&pose);
    FormFitting fit = forms_begin(mesh, origin, bones);
    hero_dress_put(&fit, &trunk);
    const FormFrame skull = { trunk.head.at, trunk.head.axes, { 0, 0, 0 } };
    const FormFrame ends = { trunk.head.at, loose_axes(&trunk), { 0, 0, 0 } };
    hero_head_put(&fit, &skull, &ends, her->has_hat);
    const FormFrame hat = hero_hat_turned(hero_hat_frame(&skull, her->sit, (1 - alpha) * SIM_DT_S),
                                          sleeves ? sleeves->hat_turn : (Vec3){ 0, 0, 0 });
    hero_scarf_put(&fit, &trunk);
    /* hands, cloth and sword touch each other: what moves one of them has to find all as points */
    fit.by_points = true;
    Drape drape = { .pose = &pose,
                    .cloth = her->outfit,
                    .alpha = alpha,
                    .bow = form_frame_point(&skull, HEAD_BOW_M),
                    .knot = form_frame_point(&trunk.pelvis, DRESS_KNOT_M),
                    .wrist_was = { left_was, right_was },
                    .katana = &katana,
                    .has_hat = her->has_hat,
                    .sleeves = sleeves };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const HandPose hand = hand_pose(her, &pose, side, alpha);
        drape.wrist[side] = hero_hand_frame(side, &hand).at;
        hero_hand_put(&fit, side, &hand);
    }
    hero_drape_put(&fit, &drape);
    const BodyPose legs = knees_drawn_in(&pose, hero_cloth_seated(her->outfit));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        if (sits) { /* under the hakama */
            hero_foot_hide(&fit, pose.joint[JOINT_PELVIS]);
        } else {
            hero_foot_put(&fit, side, &legs);
        }
    }
    hero_katana_put(&fit, &katana);
    fit.by_points = false; /* nothing touches the last ones */
    hero_hat_put(&fit, &hat, her->has_hat);
    hero_katana_put_thrown(&fit, her->thrown, pose.joint[JOINT_PELVIS], alpha);
    forms_end(&fit);
}

/* hair hangs down when she bows: its ends stay nearer to the chest */
static BodyAxes loose_axes(const TrunkFrames *trunk) {
    const BodyAxes *head = &trunk->head.axes, *chest = &trunk->chest.axes;
    return body_axes_from(vec3_lerp(head->left, chest->left, LOOSE_LAG),
                          vec3_lerp(head->up, chest->up, LOOSE_LAG));
}

/* While she gets up her knees press against the skirt between its nodes, and would look out: the
 * legs under it are drawn a little straighter then. */
static BodyPose knees_drawn_in(const BodyPose *pose, float seated) {
    BodyPose legs = *pose;
    const float share = KNEES_IN * shape_smooth(0, KNEES_BACK_BY, seated);
    for (int32_t side = 0; side < SIDE_COUNT && share > 0; side++) {
        Vec3 *knee = &legs.joint[JOINT_KNEE + side];
        const Vec3 between =
            vec3_lerp(legs.joint[JOINT_HIP + side], legs.joint[JOINT_ANKLE + side], 0.5f);
        *knee = vec3_lerp(*knee, between, share);
    }
    return legs;
}

BodyPose hero_mesh_pose(const HeroFigure *her, float alpha) {
    BodyPose pose = body_pose_at(&her->gait->body, alpha);
    if (!her->sit || !her->sit->sits) {
        const KatanaPlace katana = hero_katana_at(her->sword, &pose, alpha);
        hold_arms_off(&pose, her, &katana, alpha);
    }
    return pose;
}

static void cut_all(void) {
    hero_dress_cut();
    hero_head_cut();
    hero_scarf_cut();
    hero_hand_cut(SIDE_LEFT);
    hero_hand_cut(SIDE_RIGHT);
    hero_drape_cut();
    hero_foot_cut(SIDE_LEFT);
    hero_foot_cut(SIDE_RIGHT);
    hero_katana_cut();
    hero_hat_cut();
    hero_katana_cut_thrown();
    forms_finish();
}

static TrunkFrames trunk_frames(const BodyPose *pose) {
    return (TrunkFrames){
        { pose->joint[JOINT_PELVIS], pose->axes[TURNS_WITH_PELVIS], { 0, 0, 0 } },
        { pose->joint[JOINT_WAIST], pose->axes[TURNS_WITH_CHEST], { 0, 0, STAND_WAIST_M } },
        { pose->joint[JOINT_HEAD], pose->axes[TURNS_WITH_HEAD], { 0, 0, STAND_HEAD_M } },
    };
}

/* The skeleton knows nothing of pleats. An arm that would hang into them is swung out from the
 * shoulder, for the picture only; one that holds the sword stays where it is. */
static void hold_arms_off(BodyPose *pose, const HeroFigure *her, const KatanaPlace *katana,
                          float alpha) {
    const HeroSword *sword = her->sword;
    const BodyAxes *hips = &pose->axes[TURNS_WITH_PELVIS];
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float grips = side == SIDE_RIGHT
                                ? hero_sword_channel_at(sword, SWORD_RIGHT, alpha)
                                : fmaxf(hero_sword_channel_at(sword, SWORD_LEFT, alpha),
                                        hero_sword_channel_at(sword, SWORD_LEFT_MOUTH, alpha) *
                                            (1 - sword->left_busy));
        const float held = fmaxf(grips, hero_sit_hands(her->sit));
        const Vec3 shoulder = pose->joint[JOINT_SHOULDER + side];
        const Vec3 palm =
            vec3_lerp(pose->joint[JOINT_WRIST + side], pose->joint[JOINT_HAND + side], 0.5f);
        const Vec3 at = vec3_sub(palm, pose->joint[JOINT_PELVIS]);
        const float up_m = vec3_dot(at, hips->up), ahead_m = vec3_dot(at, hips->fwd);
        const float aside_m = vec3_dot(at, hips->left) * side_sign(side);
        const float beside = shape_smooth(HAND_LOW_M, 0, up_m) *
                             shape_smooth(2 * HAND_BESIDE_M, HAND_BESIDE_M, fabsf(ahead_m)) *
                             (1 - clampf(held, 0, 1));
        const float out_m = fmaxf(HAND_ASIDE_M - aside_m, 0) * beside;
        const float long_m = fmaxf(vec3_len(vec3_sub(palm, shoulder)), 0.1f);
        turn_arm(pose, side, vec3_scale(hips->fwd, out_m / long_m * side_sign(side)));
        if (side == SIDE_LEFT) {
            hold_arm_off_sword(pose, katana, 1 - clampf(held, 0, 1));
        }
    }
}

/* from the shoulder, as a whole */
static void turn_arm(BodyPose *pose, int32_t side, Vec3 turn) {
    const Vec3 shoulder = pose->joint[JOINT_SHOULDER + side];
    for (int32_t joint = JOINT_ELBOW; joint <= JOINT_HAND; joint += SIDE_COUNT) {
        const Vec3 arm = vec3_sub(pose->joint[joint + side], shoulder);
        pose->joint[joint + side] = vec3_add(shoulder, rotation_apply(turn, arm));
    }
}

/* Her left arm hangs and swings outside of the sword she wears. */
static void hold_arm_off_sword(BodyPose *pose, const KatanaPlace *katana, float free) {
    const BodyAxes *hips = &pose->axes[TURNS_WITH_PELVIS];
    const Vec3 shoulder = pose->joint[JOINT_SHOULDER + SIDE_LEFT];
    const Vec3 elbow = pose->joint[JOINT_ELBOW + SIDE_LEFT];
    const Vec3 hand = pose->joint[JOINT_HAND + SIDE_LEFT];
    float turn_rad = 0;
    for (int32_t i = 0; i <= ARM_LOOKS; i++) {
        const Vec3 at = vec3_lerp(elbow, hand, (float)i / ARM_LOOKS), arm = vec3_sub(at, shoulder);
        const float down_m = fmaxf(-vec3_dot(arm, hips->up), ARM_LEAST_M);
        turn_rad =
            fmaxf(turn_rad, hero_katana_clear_m(katana, at, hips->left, ARM_OFF_SWORD_M) / down_m);
    }
    turn_arm(pose, SIDE_LEFT, vec3_scale(hips->fwd, fminf(turn_rad, ARM_OUT_MAX_RAD) * free));
}

/* The right hand holds the hilt, the left one the hilt or the mouth of the sheath. Where the fist
 * is the skeleton knows; which way the handle goes through it, and how far it is closed, is told
 * here. */
static HandPose hand_pose(const HeroFigure *her, const BodyPose *pose, int32_t side, float alpha) {
    const HeroSword *sword = her->sword;
    const Vec3 wrist = pose->joint[JOINT_WRIST + side], tip = pose->joint[JOINT_HAND + side];
    const Vec3 fist = vec3_lerp(wrist, tip, 0.5f);
    const float on_hilt = clampf(
        hero_sword_channel_at(sword, side == SIDE_LEFT ? SWORD_LEFT : SWORD_RIGHT, alpha), 0, 1);
    const float on_mouth =
        side == SIDE_LEFT ? clampf(hero_sword_channel_at(sword, SWORD_LEFT_MOUTH, alpha), 0, 1) *
                                (1 - sword->left_busy)
                          : 0;
    const Vec3 to_tip = hero_sheath_at(sword, alpha).to_tip;
    HandLaid laid = hand_laid(&her->gait->body, vec3_sub(tip, wrist), side, alpha);
    if (side == SIDE_RIGHT && her->thrown && her->thrown->state == KATANA_GRIPPED) {
        const Vec3 hilt = katana_at(her->thrown, alpha).axes.fwd;
        return (HandPose){ .elbow = pose->joint[JOINT_ELBOW + side],
                           .wrist = wrist,
                           .tip = tip,
                           .chest = &pose->axes[TURNS_WITH_CHEST],
                           .grip = { fist, hilt, 1, { 0, 0, 0 } },
                           .laid = laid };
    }
    if (hero_sit_hands(her->sit) > 0) {
        const SitHand hand = hero_sit_hand_at(her->sit, side, alpha);
        laid = (HandLaid){ hand.axes, hero_sit_hands(her->sit) * (1 - hand.grips), hand.two,
                           hand.nips, hand.cups };
    }
    const BodyAxes held = hero_sword_at(sword, alpha).axes;
    const Vec3 across = rotation_apply(vec3_scale(held.fwd, sword->grip_rad), held.up);
    return (HandPose){ pose->joint[JOINT_ELBOW + side],
                       wrist,
                       tip,
                       &pose->axes[TURNS_WITH_CHEST],
                       { fist, held.fwd, on_hilt, across },
                       { vec3_add(fist, vec3_scale(to_tip, SHEATH_GRIP_M * on_mouth)),
                         vec3_scale(to_tip, -1), on_mouth, { 0, 0, 0 } },
                       laid,
                       her->gait->lives_s + OTHER_HAND_LATER_S * (float)side };
}

/* on what it reached (skeleton_reach) */
static HandLaid hand_laid(const Skeleton *body, Vec3 fingers, int32_t side, float alpha) {
    const HandShape *was = &body->hand_prev[side], *is = &body->hand[side];
    /* a palm that was nowhere yet, or is so no more, comes and goes as the other one looks */
    const Vec3 palm = was->share <= 0   ? is->palm
                      : is->share <= 0 ? was->palm
                                       : vec3_lerp(was->palm, is->palm, alpha);
    return (HandLaid){ .axes = body_axes_from(vec3_cross(palm, fingers), palm),
                       .weight = lerpf(was->share, is->share, alpha),
                       .cups = lerpf(was->cups, is->cups, alpha) };
}
