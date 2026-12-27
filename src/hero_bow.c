#include "hero_bow.h"

#include "hero_shape.h"

/* One breath down, one below, one up, as etiquette teaches the bow; the times are taste. */
#define DOWN_S 0.8f
#define BELOW_S 0.7f
/* of the way from hip to knee, upright and all the way down; over the bone: thigh and hakama */
#define PALM_FROM 0.18f
#define PALM_TO 0.76f
#define ON_THIGH_M 0.080f
#define ROUND_THIGH 0.35f /* her fingers bend with it */
/* of the way down: first her fingers let go of the hilt, then her hands go to her thighs and lie */
#define LETS_GO_BY 0.24f
#define SETS_OUT 0.12f
#define LIES_BY 0.80f
#define LETTING_GO 0.10f /* of all that the hand does */

void hero_bow_begin(HeroBow *bow) {
    bow->hold_s = (1 - bow->depth) * DOWN_S + BELOW_S;
}

void hero_bow_step(HeroBow *bow, bool may, float dt_s) {
    bow->hold_s = may ? fmaxf(bow->hold_s - dt_s, 0) : 0;
    bow->depth = clampf(bow->depth + (bow->hold_s > 0 ? dt_s : -dt_s) / DOWN_S, 0, 1);
}

float hero_bow_rad(const HeroBow *bow, float deepest_rad) {
    return deepest_rad * bow->depth * bow->depth * (3 - 2 * bow->depth);
}

float hero_bow_hands(const HeroBow *bow, Skeleton *body) {
    const float share = lerpf(LETTING_GO * shape_smooth(0, LETS_GO_BY, bow->depth), 1,
                              shape_smooth(SETS_OUT, LIES_BY, bow->depth));
    for (int32_t side = 0; side < SIDE_COUNT && share > 0; side++) {
        const Vec3 hip = body->joint[joint_of(JOINT_HIP, side)];
        const Vec3 thigh = vec3_sub(body->joint[joint_of(JOINT_KNEE, side)], hip);
        const Vec3 out = vec3_norm(vec3_cross(thigh, body->pelvis.left));
        const Vec3 inwards = vec3_scale(body->pelvis.left, -0.25f * side_sign(side));
        const Vec3 fingers = vec3_norm(vec3_add(vec3_norm(thigh), inwards));
        const float down = lerpf(PALM_FROM, PALM_TO, bow->depth);
        const Vec3 on_thigh = vec3_add(vec3_scale(thigh, down), vec3_scale(out, ON_THIGH_M));
        const Vec3 wrist = vec3_sub(vec3_add(hip, on_thigh), vec3_scale(fingers, 0.5f * HAND_M));
        const Vec3 elbow = { -0.4f, 0, -1 };
        skeleton_reach(body, side,
                       &(ArmGoal){ .wrist = wrist,
                                   .fingers = fingers,
                                   .pole = body_axes_vector(&body->pelvis, elbow),
                                   .share = share,
                                   .palm = vec3_scale(out, -1),
                                   .cups = ROUND_THIGH });
    }
    return share;
}
