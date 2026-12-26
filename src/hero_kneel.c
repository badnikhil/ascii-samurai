#include "hero_kneel.h"

#include <math.h>

#include "fnv.h"
#include "hero_shape.h"
#include "rotation.h"
#include "stance.h"

#define DOWN_S 1.7f
#define RISES_S 1.5f
/* The hand, m/s: with care slower than a fish is afraid of, or as one snatches. */
#define CARE_MPS 0.22f
#define QUICK_MPS 1.5f
#define SHUTS_MPS 0.9f
#define CARRIES_MPS 0.55f
#define SHUTS_S 0.12f /* fingers round a thing that lies in the palm; by eye */
#define HAND_EASE_S 0.07f
#define OUT_S 1.7f
#define BOTH_S 0.55f
#define HOVERS_M 0.09f /* over the water */
#define DEEPEST_M 0.21f
/* where it can go: ahead and to the left of the spot */
#define NEAREST_M 0.46f
#define FARTHEST_M 0.95f
#define LEFTMOST_M 0.16f
#define RIGHTMOST_M (-0.50f)
#define CARRY_M { 0.55f, -0.12f, 0.37f } /* a fish, before her breast and over the water */

/* The posture from the spot: ahead, left, up. The lengths of her bones say the rest. By eye. */
#define KNEE_AHEAD_M 0.08f
#define KNEE_UP_M 0.062f
#define BACK_FOOT_M { -0.405f, -0.115f }
#define BACK_HEEL_M 0.10f
#define FRONT_FOOT_M { 0.07f, 0.150f }
#define FRONT_YAW_RAD 0.30f
#define HIPS_BACK_M (-0.13f) /* she sits on her heel a little ... */
#define HIPS_AHEAD_M 0.08f   /* ... and comes off it to reach out */
#define LEAN_RAD 0.20f
#define LEAN_MOST_RAD 1.46f
#define LEAN_PER_S 9.0f
#define LEAN_LOOKS 9
#define TWIST_RAD 0.42f /* her right shoulder ahead */
#define ARM_BENT 0.965f /* of its length: so far she stretches it by choice */
#define ARM_MOST 0.995f
#define PALM_M 0.085f /* its middle from the wrist */
#define ON_KNEE_M 0.085f
#define ON_THIGH_M 0.115f
#define BOWS_RAD 0.34f /* on her way down and up */
#define FEET_EASE_S 0.12f
#define GOES_AHEAD_M 0.05f /* her weight over the front foot, on the way */
#define SETTLES_M 0.014f
#define BREATHS_HZ 0.24f
#define BREATH_RAD 0.010f

static Vec3 hand_goal(const HeroKneel *kneel, const KneelWish *wish);
static Vec3 from_spot(const HeroKneel *kneel, Vec3 at);
static Vec3 way_of(const HeroKneel *kneel, Vec3 way);
static void note_feet(HeroKneel *kneel, const HeroGait *gait, float dt_s);
static Stance legs_of(const HeroKneel *kneel);
static void bend(const HeroKneel *kneel, const HeroGait *gait, float lean_rad, Stance *stance);
static float lean_wanted(const HeroKneel *kneel, const HeroGait *gait, Stance stance, Vec3 palm);
static StanceHand on_knee(const HeroKneel *kneel, const Skeleton *body);
static StanceHand on_thigh(const HeroKneel *kneel, const Skeleton *body);
static StanceHand reaching(const HeroKneel *kneel, const Skeleton *body, Vec3 palm, int32_t side);
static StanceHand between(const StanceHand *a, const StanceHand *b, float share);
static void take_over(Skeleton *body, const Skeleton *from, float share);
static float eased(float share) {
    return shape_smooth(0, 1, share);
}
static float toward(float from, float to, float most) {
    return from + clampf(to - from, -most, most);
}

void hero_kneel_begin(HeroKneel *kneel, Vec2 spot, float faces_rad, float surface_m) {
    *kneel = (HeroKneel){ .state = KNEEL_GOES,
                          .spot = spot,
                          .faces_rad = faces_rad,
                          .surface_m = surface_m,
                          .closes_s = -1,
                          .lean_rad = LEAN_RAD,
                          .hand = { 0.68f, -0.12f, 0.1f } };
}

void hero_kneel_rise(HeroKneel *kneel) {
    kneel->state = KNEEL_RISES;
}

void hero_kneel_step(HeroKneel *kneel, const KneelWish *wish, float dt_s) {
    const bool is_there = kneel->down >= 1 && kneel->state == KNEEL_DOWN;
    const bool is_asked = vec2_len(wish->way) > 0 || wish->sinks || wish->holds;
    kneel->time_s += dt_s;
    kneel->down = clampf(
        kneel->down + (kneel->state == KNEEL_RISES ? -dt_s / RISES_S : dt_s / DOWN_S), 0, 1);
    kneel->out = toward(kneel->out, is_there && (is_asked || kneel->out > 0), dt_s / OUT_S);
    kneel->both = toward(kneel->both, wish->holds, dt_s / BOTH_S);
    if (kneel->closes_s >= 0) {
        kneel->closes_s = kneel->closes_s < SHUTS_S ? kneel->closes_s + dt_s : -1;
    }
    const float under_m = kneel->surface_m - kneel->floor_m;
    const bool is_shut = kneel->closes_s >= 0 || wish->holds;
    if (!wish->sinks && !is_shut && kneel->hand_mps.z < 0 && kneel->hand.z < under_m) {
        kneel->closes_s = 0; /* the key was let go of */
    }
    const Vec3 goal = hand_goal(kneel, wish);
    const float most_mps = wish->holds            ? CARRIES_MPS
                           : kneel->closes_s >= 0 ? SHUTS_MPS
                           : wish->quick          ? QUICK_MPS
                                                  : CARE_MPS;
    const Vec3 left_m = vec3_sub(goal, kneel->hand);
    const float mps = fminf(vec3_len(left_m) / (2 * HAND_EASE_S), most_mps);
    kneel->hand_mps = vec3_lerp(kneel->hand_mps, vec3_scale(vec3_norm(left_m), mps),
                                1 - expf(-dt_s / HAND_EASE_S));
    kneel->hand = vec3_add(kneel->hand, vec3_scale(kneel->hand_mps, dt_s));
    const bool in_water = kneel->hand.z < under_m;
    kneel->turned = toward(kneel->turned, in_water || is_shut, dt_s / 0.45f);
    kneel->cupped = toward(kneel->cupped, is_shut ? 1.0f : in_water ? 0.25f : 0,
                           dt_s / (is_shut ? SHUTS_S : 0.4f));
}

bool hero_kneel_closed(const HeroKneel *kneel, float dt_s) {
    return kneel->closes_s >= SHUTS_S && kneel->closes_s < SHUTS_S + dt_s;
}

/* What the keys ask lies as far ahead as it takes to go at their speed. */
static Vec3 hand_goal(const HeroKneel *kneel, const KneelWish *wish) {
    const float under_m = kneel->surface_m - kneel->floor_m;
    if (wish->holds) {
        Vec3 carry = CARRY_M;
        carry.z = wish->sinks ? under_m - 0.16f : carry.z;
        return carry;
    }
    const Vec2 way = vec2_rot(wish->way, -kneel->faces_rad);
    const float ahead_m = 2 * HAND_EASE_S * (wish->quick ? QUICK_MPS : CARE_MPS);
    const bool is_shut = kneel->closes_s >= 0;
    return (Vec3){ clampf(kneel->hand.x + (is_shut ? 0 : way.x * ahead_m), NEAREST_M, FARTHEST_M),
                   clampf(kneel->hand.y + (is_shut ? 0 : way.y * ahead_m), RIGHTMOST_M, LEFTMOST_M),
                   wish->sinks ? under_m - DEEPEST_M : under_m + HOVERS_M };
}

static Vec3 way_of(const HeroKneel *kneel, Vec3 way) {
    const Vec2 to = vec2_rot((Vec2){ way.x, way.y }, kneel->faces_rad);
    return (Vec3){ to.x, to.y, way.z };
}

static Vec3 from_spot(const HeroKneel *kneel, Vec3 at) {
    return vec3_add((Vec3){ kneel->spot.x, kneel->spot.y, kneel->floor_m }, way_of(kneel, at));
}

void hero_kneel_pose(HeroKneel *kneel, HeroGait *gait, HeroSit *hands, float dt_s) {
    const Skeleton stands = gait->body;
    Skeleton *body = &gait->body;
    note_feet(kneel, gait, dt_s);
    Stance stance = legs_of(kneel);
    const float out = eased(kneel->out), both = eased(kneel->both);
    Vec3 palm = from_spot(kneel, kneel->hand);
    bend(kneel, gait, kneel->lean_rad, &stance);
    stance_pose(&stance, &HER_BUILD, body);
    const StanceHand rests = on_thigh(kneel, body);
    StanceHand reach = reaching(kneel, body, palm, SIDE_RIGHT);
    StanceHand right = between(&rests, &reach, out);
    palm = vec3_add(right.wrist, vec3_scale(right.axes.fwd, PALM_M));
    const float lean = lerpf(LEAN_RAD, lean_wanted(kneel, gait, stance, right.wrist), out);
    /* a critically damped spring: her back has weight */
    kneel->lean_radps += (LEAN_PER_S * LEAN_PER_S * (lean - kneel->lean_rad) -
                          2 * LEAN_PER_S * kneel->lean_radps) *
                         dt_s;
    kneel->lean_rad += kneel->lean_radps * dt_s;
    bend(kneel, gait, kneel->lean_rad, &stance);
    stance_pose(&stance, &HER_BUILD, body);
    const float share = shape_smooth(0.12f, 0.85f, kneel->down);
    StanceHand left = on_knee(kneel, body);
    if (both > 0) {
        const Vec3 beside = vec3_add(palm, way_of(kneel, (Vec3){ 0, 0.21f, 0 }));
        const StanceHand helps = reaching(kneel, body, beside, SIDE_LEFT);
        left = between(&left, &helps, both);
    }
    const StanceHand *to[SIDE_COUNT] = { [SIDE_LEFT] = &left, [SIDE_RIGHT] = &right };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 hung = stands.joint[joint_of(JOINT_WRIST, side)];
        const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, side)];
        const Vec3 arm = vec3_sub(vec3_lerp(hung, to[side]->wrist, share), shoulder);
        const float most_m = ARM_MOST * (UPPER_ARM_M + FOREARM_M), far_m = vec3_len(arm);
        stance.hand[side].wrist =
            vec3_add(shoulder, vec3_scale(arm, fminf(most_m / fmaxf(far_m, 0.01f), 1)));
        stance.hand[side].axes = to[side]->axes;
        const Vec3 hung_way = vec3_sub(stands.joint[joint_of(JOINT_HAND, side)], hung);
        const Vec3 fingers =
            vec3_norm(vec3_lerp(vec3_norm(hung_way), to[side]->axes.fwd, share));
        kneel->palm_prev[side] = kneel->palm[side];
        kneel->palm[side] = vec3_add(stance.hand[side].wrist, vec3_scale(fingers, PALM_M));
        hands->hand_prev[side] = hands->hand[side];
        hands->hand[side] =
            (SitHand){ .axes = to[side]->axes,
                       .cups = side == SIDE_RIGHT ? kneel->cupped : 0.8f * both };
    }
    hands->hands_left = share;
    stance_pose(&stance, &HER_BUILD, body);
    take_over(body, &stands, shape_smooth(0, 0.16f, kneel->down));
}

/* Under the posture the gait may still set a foot right: that is no reason for a jerk. */
static void note_feet(HeroKneel *kneel, const HeroGait *gait, float dt_s) {
    const bool begins = kneel->time_s <= dt_s;
    const float share = begins ? 1 : 1 - expf(-dt_s / FEET_EASE_S);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Foot *foot = &gait->foot[side];
        kneel->stood[side] = vec3_lerp(kneel->stood[side], foot->sole, share);
        kneel->stood_rad[side] +=
            share * remainderf(foot->heading_rad - kneel->stood_rad[side], TAU_F);
    }
}

/* Her feet and hips. First the left foot goes ahead, then the right one back, and over the two her
 * weight comes down. */
static Stance legs_of(const HeroKneel *kneel) {
    static const Vec2 FEET[SIDE_COUNT] = { [SIDE_LEFT] = FRONT_FOOT_M,
                                           [SIDE_RIGHT] = BACK_FOOT_M };
    static const Vec2 GOES[SIDE_COUNT] = { [SIDE_LEFT] = { 0, 0.34f },
                                           [SIDE_RIGHT] = { 0.26f, 0.64f } };
    const float d = kneel->down;
    Stance stance = { .pelvis_rad = kneel->faces_rad };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float share = shape_smooth(GOES[side].x, GOES[side].y, d);
        const Vec3 there = from_spot(kneel, (Vec3){ FEET[side].x, FEET[side].y, 0 });
        Vec3 at = vec3_lerp(kneel->stood[side], there, share);
        at.z += 0.055f * sinf(PI_F * share);
        const float yaw = kneel->faces_rad + (side == SIDE_LEFT ? FRONT_YAW_RAD : 0);
        stance.foot[side] = (StanceFoot){
            at, kneel->stood_rad[side] + share * remainderf(yaw - kneel->stood_rad[side], TAU_F),
            side == SIDE_RIGHT ? BACK_HEEL_M * shape_smooth(0.30f, 0.60f, d) : 0
        };
    }
    return stance;
}

/* Trunk and head for that lean, and the hips so that the right knee stays on the ground. */
static void bend(const HeroKneel *kneel, const HeroGait *gait, float lean_rad, Stance *stance) {
    const float d = kneel->down, share = shape_smooth(0.12f, 0.92f, d);
    const float reaches = clampf((lean_rad - LEAN_RAD) / (LEAN_MOST_RAD - LEAN_RAD), 0, 1);
    const float ahead_m = lerpf(HIPS_BACK_M, HIPS_AHEAD_M, reaches), off_m = ahead_m - KNEE_AHEAD_M;
    const float settles_m = SETTLES_M * sinf(PI_F * clampf((d - 0.80f) / 0.20f, 0, 1));
    const float over_knee_m = sqrtf(THIGH_M * THIGH_M - off_m * off_m);
    const Vec3 low = { ahead_m, 0, KNEE_UP_M + over_knee_m - settles_m };
    const Vec3 up = { kneel->spot.x, kneel->spot.y, kneel->floor_m + gait->hips_m };
    stance->hips = vec3_lerp(up, from_spot(kneel, low), share);
    const Vec3 forward = { GOES_AHEAD_M * sinf(PI_F * share), 0, 0 };
    stance->hips = vec3_add(stance->hips, way_of(kneel, forward));
    const float breath = BREATH_RAD * sinf(TAU_F * BREATHS_HZ * kneel->time_s);
    const float bows = lerpf(0.03f, lean_rad + breath, share) + BOWS_RAD * sinf(PI_F * share);
    const float out = eased(kneel->out) * share;
    const float aside = atan2f(kneel->hand.y + 0.12f, kneel->hand.x) * out;
    const float way_rad = kneel->faces_rad + 0.6f * aside;
    const float slope = tanf(fminf(bows, LEAN_MOST_RAD + 0.02f));
    stance->lean = (Vec2){ slope * cosf(way_rad), slope * sinf(way_rad) };
    stance->chest_rad = kneel->faces_rad + TWIST_RAD * out * (1 - kneel->both) + aside;
    stance->head_rad = kneel->faces_rad + aside;
    stance->bow = tanf(clampf(0.10f + 0.28f * share + 0.42f * bows, 0, 0.92f));
}

/* the least that lets her arm reach the wrist's place */
static float lean_wanted(const HeroKneel *kneel, const HeroGait *gait, Stance stance, Vec3 wrist) {
    float low = LEAN_RAD, high = LEAN_MOST_RAD;
    for (int32_t i = 0; i < LEAN_LOOKS; i++) {
        const float half = 0.5f * (low + high);
        Skeleton tried;
        bend(kneel, gait, half, &stance);
        stance_pose(&stance, &HER_BUILD, &tried);
        const float far_m = vec3_len(vec3_sub(tried.joint[JOINT_SHOULDER + SIDE_RIGHT], wrist));
        if (far_m > ARM_BENT * (UPPER_ARM_M + FOREARM_M)) {
            low = half;
        } else {
            high = half;
        }
    }
    return high;
}

static StanceHand laid(Vec3 palm, Vec3 fingers, Vec3 from_palm) {
    const BodyAxes axes = body_axes_from(vec3_cross(from_palm, fingers), from_palm);
    return (StanceHand){ vec3_sub(palm, vec3_scale(axes.fwd, PALM_M)), axes };
}

/* over the knee-cap, the fingers down its front */
static StanceHand on_knee(const HeroKneel *kneel, const Skeleton *body) {
    const Vec3 knee = body->joint[JOINT_KNEE + SIDE_LEFT];
    const Vec3 off = way_of(kneel, (Vec3){ 0.35f, 0, 0.94f });
    return laid(vec3_add(knee, vec3_scale(off, ON_KNEE_M)),
                way_of(kneel, (Vec3){ 0.90f, -0.25f, -0.36f }), vec3_scale(off, -1));
}

static StanceHand on_thigh(const HeroKneel *kneel, const Skeleton *body) {
    const Vec3 hip = body->joint[JOINT_HIP + SIDE_RIGHT];
    const Vec3 knee = body->joint[JOINT_KNEE + SIDE_RIGHT];
    const Vec3 along = vec3_norm(vec3_sub(knee, hip));
    const Vec3 ahead = way_of(kneel, (Vec3){ 1, 0, 0.25f });
    const Vec3 off = vec3_norm(vec3_sub(ahead, vec3_scale(along, vec3_dot(ahead, along))));
    const Vec3 palm = vec3_add(vec3_lerp(hip, knee, 0.42f), vec3_scale(off, ON_THIGH_M));
    return laid(palm, vec3_add(along, way_of(kneel, (Vec3){ 0, 0.35f, 0 })), vec3_scale(off, -1));
}

/* It goes in like a blade, the thumb up, and turns under what it wants to hold. */
static StanceHand reaching(const HeroKneel *kneel, const Skeleton *body, Vec3 palm, int32_t side) {
    const Vec3 shoulder = body->joint[joint_of(JOINT_SHOULDER, side)];
    const float turn = 0.5f * PI_F * (side == SIDE_RIGHT ? eased(kneel->turned) : 1);
    const Vec3 arm = vec3_norm(vec3_sub(palm, shoulder));
    const Vec3 flat = way_of(kneel, (Vec3){ 0.95f, 0.25f * -side_sign(side), -0.10f });
    const Vec3 fingers = vec3_lerp(vec3_add(arm, vec3_scale(flat, 0.6f)), flat, sinf(turn));
    const Vec3 in = way_of(kneel, (Vec3){ 0, -side_sign(side), 0 });
    return laid(palm, vec3_norm(fingers),
                vec3_add(vec3_scale(in, cosf(turn)), (Vec3){ 0, 0, sinf(turn) }));
}

static StanceHand between(const StanceHand *a, const StanceHand *b, float share) {
    const Vec3 turn = vec3_scale(rotation_between(&a->axes, &b->axes), share);
    return (StanceHand){ vec3_lerp(a->wrist, b->wrist, share),
                         body_axes_from(rotation_apply(turn, a->axes.left),
                                        rotation_apply(turn, a->axes.up)) };
}

/* at the very beginning and end the posture is still that of the gait */
static void take_over(Skeleton *body, const Skeleton *from, float share) {
    for (int32_t i = 0; i < JOINT_COUNT; i++) {
        body->joint[i] = vec3_lerp(from->joint[i], body->joint[i], share);
    }
    BodyAxes *now[] = { &body->pelvis, &body->chest, &body->head };
    const BodyAxes *was[] = { &from->pelvis, &from->chest, &from->head };
    for (int32_t i = 0; i < 3; i++) {
        *now[i] = body_axes_from(vec3_lerp(was[i]->left, now[i]->left, share),
                                 vec3_lerp(was[i]->up, now[i]->up, share));
    }
}

/* the joints are in the gait's */
uint32_t hero_kneel_hash(const HeroKneel *kneel) {
    const uint32_t state = (uint32_t)kneel->state;
    const float all[] = { kneel->spot.x,   kneel->spot.y,     kneel->faces_rad, kneel->goes_s,
                          kneel->floor_m,  kneel->surface_m,  kneel->down,      kneel->out,
                          kneel->lean_rad, kneel->lean_radps, kneel->time_s,    kneel->turned,
                          kneel->cupped,   kneel->closes_s,   kneel->both };
    const Vec3 places[] = { kneel->hand, kneel->hand_mps, kneel->palm[0], kneel->palm[1] };
    const uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &state, sizeof state);
    return fnv1a_bytes(fnv1a_bytes(hash, all, sizeof all), places, sizeof places);
}
