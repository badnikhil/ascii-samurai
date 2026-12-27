#include "knocker_hand.h"

#include "fnv.h"

#define REACHES_S 0.55f
/* TASTE: so far she bends for something at the height of her knees, the back and the knees half */
#define LEANS 0.95f
#define SINKS_M 0.24f
#define NEAREST_M 0.22f /* from her middle, over the ground */
#define FARTHEST_M 0.80f
#define BEFORE_HER 0.35f /* the cosine between her way and the way to it */
#define PALM_M (0.5f * HAND_M)
#define PALM_THICK_M 0.018f
#define TOUCHES_M 0.03f

static Vec3 place_for_palm(const WaterKnocker *knocker) {
    return knocker_place(knocker, knocker->turn_rad, KNOCKER_HAND_AT_M,
                         KNOCKER_RADIUS_M + PALM_THICK_M);
}

bool knocker_hand_is_near(const WaterKnocker *knocker, const Skeleton *body) {
    const Vec3 to = vec3_sub(place_for_palm(knocker), body->joint[JOINT_PELVIS]);
    const float far_m = vec2_len((Vec2){ to.x, to.y });
    const float ahead_m = to.x * body->pelvis.fwd.x + to.y * body->pelvis.fwd.y;
    return knocker->is_there && far_m > NEAREST_M && far_m < FARTHEST_M &&
           ahead_m > BEFORE_HER * far_m;
}

void knocker_hand_wish(KnockerHand *hand, const WaterKnocker *knocker, const Skeleton *body,
                       bool wants, float dt_s) {
    if (!knocker->is_there) {
        return;
    }
    const Vec3 to = vec3_sub(place_for_palm(knocker), body->joint[JOINT_PELVIS]);
    const bool can = knocker_hand_is_near(knocker, body);
    if (hand->reach == 0) { /* the hand on whose side it is */
        const float left_m = to.x * body->pelvis.left.x + to.y * body->pelvis.left.y;
        hand->side = left_m > 0 ? SIDE_LEFT : SIDE_RIGHT;
    }
    hand->reach = clampf(hand->reach + (wants && can ? dt_s : -dt_s) / REACHES_S, 0, 1);
    hand->is_on = hand->is_on && hand->reach > 0;
}

void knocker_hand_stance(const KnockerHand *hand, HeroStance *stance) {
    const float share = smoothf(0, 1, hand->reach);
    stance->lean += LEANS * share;
    stance->sink_m += SINKS_M * share;
}

void knocker_hand_reach(KnockerHand *hand, const WaterKnocker *knocker, Skeleton *body) {
    if (hand->reach == 0) {
        return;
    }
    Vec3 *joint = body->joint;
    const float share = smoothf(0, 1, hand->reach);
    const Vec3 shoulder = joint[joint_of(JOINT_SHOULDER, hand->side)];
    const Vec3 palm = place_for_palm(knocker);
    /* the fingers lie level across the tube, away from her */
    const Vec3 fingers = vec3_norm((Vec3){ palm.x - shoulder.x, palm.y - shoulder.y, 0 });
    const Vec3 elbow_to =
        body_axes_vector(&body->chest, (Vec3){ -0.5f, 0.7f * side_sign(hand->side), -0.4f });
    const ArmGoal goal = { .wrist = vec3_sub(palm, vec3_scale(fingers, PALM_M)),
                           .fingers = fingers,
                           .pole = elbow_to,
                           .share = share,
                           .palm = { 0, 0, -1 } };
    skeleton_reach(body, hand->side, &goal);
    const Vec3 wrist = joint[joint_of(JOINT_WRIST, hand->side)];
    const Vec3 really = vec3_add(wrist, vec3_scale(fingers, PALM_M));
    hand->is_on = vec3_len(vec3_sub(really, palm)) < TOUCHES_M;
}

/* her joints are in the hash of the gait */
uint32_t knocker_hand_hash(const KnockerHand *hand) {
    const uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &hand->reach, sizeof hand->reach);
    return fnv1a_bytes(hash, &hand->side, sizeof hand->side);
}
