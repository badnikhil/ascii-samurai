#include "duel_opening.h"

#include "clock.h"
#include "hero_shape.h"
#include "physics_constants.h"
#include "rotation.h"

#define FACES_RAD (-1.0f) /* from the way they come: the river is behind her, the light before */
#define THROWN_AT_S 1.9f
#define THROWN_MPS 22.0f
#define FLIGHT_S 0.6f
#define THEY_COME_AT_S 1.0f /* the camera does not see them yet */
#define EYES_OPEN_AT_S 3.5f
#define EYES_OPEN_IN_S 0.35f
#define PULLS_BACK_AT_S 3.9f
/* she gets up */
#define LETS_GO_AT_S 4.3f
#define RISES_S 1.7f
#define SKIRT_FALLS 0.95f /* her clothes hang down after that share of it */
#define BOWS_RAD 0.40f
#define BOW_ENDS 0.85f
#define FOOT_UP_M 0.13f
#define HAND_GOES_S 0.55f
#define HAND_AHEAD_M 0.16f /* on its way down, or it would pass her shoulder too near */
#define PALM_M (0.5f * HAND_M)
#define RIGHT_GRIP_M 0.055f /* behind the guard */
#define ON_SHEATH_M 0.07f   /* past its mouth */
/* her sword, shares of RISES_S; then the draw */
#define SASH_FROM 0.30f
#define SASH_TO 0.80f
#define CLEARS_HER_M 0.13f
#define LIFTS_M 0.13f
#define TURNS_AT_S 5.70f /* the sheath, back and flat, while the blade comes out */
#define TURNS_IN_S 0.40f
#define DRAWS_AT_S 5.72f
#define DRAWS_IN_S 0.55f
#define LOWERS_IN_S 0.65f
#define OVER_S (DRAWS_AT_S + DRAWS_IN_S + LOWERS_IN_S)
#define SWINGS_AHEAD_M 0.12f
/* the thrown one falls and lies there */
#define FALLS_ASIDE_MPS 1.2f /* out of her way: a flick of her fingers */
#define LIES_UP_M 0.025f

/* from the ground under her hips: forward, left, up */
static const Vec3 LAP_MOUTH_M = { 0.24f, -0.17f, 0.235f };
static const Vec3 LAP_WAY = { -0.10f, 1, -0.03f };
static const Vec3 EDGE_WORN = { 0, 0, 1 }, EDGE_FLAT = { 0.48f, 0.87f, 0 }; /* of her pelvis */

typedef struct { /* of a foot: so far of RISES_S it sets out and stands */
    float from, to;
} Step;
static const Step STEP[SIDE_COUNT] = { [SIDE_RIGHT] = { 0.08f, 0.52f },
                                       [SIDE_LEFT] = { 0.42f, 0.92f } };

static void sit_still(DuelOpening *opening, const HerParts *her, float dt_s);
static void let_go(DuelOpening *opening, const HerParts *her);
static void falls(DuelOpening *opening, ThrownKatana *thrown, const Terrain *terrain);
static void rise_trunk(const DuelOpening *opening, Skeleton *body, const Skeleton *to);
static void rise_leg(const DuelOpening *opening, Skeleton *body, const Skeleton *to, int32_t side);
static KatanaPose move_sword(const DuelOpening *opening, const HerParts *her, const Fighter *she);
static void move_arms(const DuelOpening *opening, const HerParts *her, const KatanaPose *sword,
                      const Fighter *she);
static void let_hands_go(const HerParts *her, float left);
static BodyAxes along(Vec3 fwd, Vec3 edge);

float duel_opening_heading(Vec2 way) {
    return atan2f(way.y, way.x) + FACES_RAD;
}

static Vec3 level_turned(Vec3 v, float rad) {
    const Vec2 to = vec2_rot((Vec2){ v.x, v.y }, rad);
    return (Vec3){ to.x, to.y, v.z };
}

void duel_opening_begin(DuelOpening *opening, HeroSit *sit) {
    *opening = (DuelOpening){ .runs = true };
    opening->lap = (Sheath){ vec3_add(sit->at, level_turned(LAP_MOUTH_M, sit->heading_rad)),
                             vec3_norm(level_turned(LAP_WAY, sit->heading_rad)) };
    sit->laid = (KatanaPose){ opening->lap.mouth, along(opening->lap.to_tip, EDGE_WORN) };
}

bool duel_opening_they_come(const DuelOpening *opening) {
    return !opening->runs || opening->time_s >= THEY_COME_AT_S;
}

bool duel_opening_is_near(const DuelOpening *opening) {
    return opening->runs && opening->time_s < PULLS_BACK_AT_S;
}

bool duel_opening_catches(const DuelOpening *opening, const HeroSit *sit) {
    return opening->runs && sit->sits && sit->held_s >= 0 && sit->held_s < SIM_DT_S;
}

static float risen(const DuelOpening *opening) {
    return (opening->time_s - LETS_GO_AT_S) / RISES_S;
}

void duel_opening_step(DuelOpening *opening, const HerParts *her, const Fighter *she,
                       const Terrain *terrain, float dt_s) {
    const float was_s = opening->time_s;
    opening->time_s += dt_s;
    skeleton_begin_step(her->body);
    if (opening->time_s < LETS_GO_AT_S) {
        sit_still(opening, her, dt_s);
        return;
    }
    if (was_s < LETS_GO_AT_S) {
        let_go(opening, her);
    }
    hero_cloth_stand_up(her->outfit,
                        risen(opening) < SKIRT_FALLS
                            ? dt_s / (SKIRT_FALLS * RISES_S + LETS_GO_AT_S + dt_s - opening->time_s)
                            : 1);
    falls(opening, her->thrown, terrain);
    rise_trunk(opening, her->body, &she->body);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        rise_leg(opening, her->body, &she->body, side);
    }
    const KatanaPose sword = move_sword(opening, her, she);
    move_arms(opening, her, &sword, she);
    opening->runs = opening->time_s < OVER_S;
}

bool duel_opening_drops(const DuelOpening *opening) {
    const float since_s = opening->time_s - LETS_GO_AT_S - opening->falls_s;
    return opening->runs && opening->falls_s > 0 && since_s >= 0 && since_s < SIM_DT_S;
}

static bool passes(const DuelOpening *opening, float at_s, float dt_s) {
    return opening->time_s >= at_s && opening->time_s - dt_s < at_s;
}

static void sit_still(DuelOpening *opening, const HerParts *her, float dt_s) {
    if (passes(opening, THROWN_AT_S, dt_s)) { /* from where they are */
        const KatanaThrow how = hero_sit_throw_at(her->sit, -FACES_RAD, THROWN_MPS, FLIGHT_S);
        katana_throw(her->thrown, &how);
    }
    if (passes(opening, EYES_OPEN_AT_S, dt_s)) {
        hero_sit_eyes(her->sit, 1, EYES_OPEN_IN_S);
    }
    katana_step(her->thrown, dt_s);
    hero_sit_step(her->sit, her->body, her->thrown, dt_s);
}

static Vec3 within(const BodyAxes *axes, Vec3 v) {
    return (Vec3){ vec3_dot(v, axes->fwd), vec3_dot(v, axes->left), vec3_dot(v, axes->up) };
}

static void let_go(DuelOpening *opening, const HerParts *her) {
    const Sheath lap = opening->lap;
    const BodyAxes *hips = &her->body->pelvis;
    opening->sat = *her->body;
    opening->let_go = her->thrown->pose;
    her->sit->sits = false;
    her->sword->sheath = lap;
    her->sword->axes = her->sit->laid.axes;
    her->sword->sweep.base = lap.mouth;
    her->sword->sweep.tip = vec3_add(lap.mouth, vec3_scale(lap.to_tip, BLADE_M));
    opening->lap = (Sheath){ within(hips, vec3_sub(lap.mouth, her->body->joint[JOINT_PELVIS])),
                             within(hips, lap.to_tip) };
}

/* flat onto the ground beside her; there it stays */
static void falls(DuelOpening *opening, ThrownKatana *thrown, const Terrain *terrain) {
    const KatanaPose *from = &opening->let_go;
    const float ground_m = terrain_height(terrain, from->guard.x, from->guard.y) + LIES_UP_M;
    const float deep_m = fmaxf(from->guard.z - ground_m, 0.01f);
    opening->falls_s = sqrtf(2 * deep_m / GRAVITY_MPS2);
    const float t = fminf(opening->time_s - LETS_GO_AT_S, opening->falls_s),
                share = t / opening->falls_s;
    const Vec3 up = { 0, 0, 1 }, level = vec3_norm((Vec3){ from->axes.fwd.x, from->axes.fwd.y, 0 });
    const BodyAxes flat = body_axes_from(up, vec3_cross(level, up));
    const Vec3 turn = vec3_scale(rotation_between(&from->axes, &flat), share);
    KatanaPose pose = { from->guard, body_axes_from(rotation_apply(turn, from->axes.left),
                                                    rotation_apply(turn, from->axes.up)) };
    pose.guard = vec3_add(pose.guard, vec3_scale(vec3_cross(up, level), FALLS_ASIDE_MPS * t));
    pose.guard.z -= deep_m * share * share;
    katana_hold(thrown, &pose);
}

static BodyAxes turned_between(const BodyAxes *from, const BodyAxes *to, float share, float bow) {
    const Vec3 turn = vec3_scale(rotation_between(from, to), share);
    const Vec3 left = rotation_apply(turn, from->left), up = rotation_apply(turn, from->up);
    return body_axes_from(left, rotation_apply(vec3_scale(left, bow), up));
}

typedef struct { /* a part of her trunk, as she sat, as she will stand, and now */
    const Skeleton *sat, *stands;
    const BodyAxes *from, *to, *now;
    float share;
} Part;

/* puts a joint where it belongs on that part, from the joint `on` */
static void hang(Vec3 joint[], const Part *part, Joint which, Joint on) {
    const Vec3 a = vec3_sub(part->sat->joint[which], part->sat->joint[on]),
               z = vec3_sub(part->stands->joint[which], part->stands->joint[on]);
    const Vec3 at = vec3_lerp(within(part->from, a), within(part->to, z), part->share);
    joint[which] = vec3_add(joint[on], body_axes_vector(part->now, at));
}

/* She bows a little on her way up, as whoever gets up from the ground. */
static void rise_trunk(const DuelOpening *opening, Skeleton *body, const Skeleton *to) {
    const Skeleton *sat = &opening->sat;
    const float u = clampf(risen(opening), 0, 1), share = shape_smooth(0.12f, 1, u);
    const float bow = BOWS_RAD * sinf(PI_F * shape_smooth(0, BOW_ENDS, u));
    Vec3 *joint = body->joint;
    body->pelvis = turned_between(&sat->pelvis, &to->pelvis, share, 0.5f * bow);
    body->chest = turned_between(&sat->chest, &to->chest, share, bow);
    body->head = turned_between(&sat->head, &to->head, share, 0.3f * bow);
    joint[JOINT_PELVIS] = vec3_lerp(sat->joint[JOINT_PELVIS], to->joint[JOINT_PELVIS], share);
    const Part pelvis = { sat, to, &sat->pelvis, &to->pelvis, &body->pelvis, share },
               chest = { sat, to, &sat->chest, &to->chest, &body->chest, share },
               head = { sat, to, &sat->head, &to->head, &body->head, share };
    hang(joint, &pelvis, JOINT_WAIST, JOINT_PELVIS);
    hang(joint, &chest, JOINT_NECK, JOINT_WAIST);
    hang(joint, &head, JOINT_HEAD, JOINT_NECK);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        hang(joint, &pelvis, joint_of(JOINT_HIP, side), JOINT_PELVIS);
        hang(joint, &chest, joint_of(JOINT_SHOULDER, side), JOINT_NECK);
    }
}

/* from the instep that lies on the ground, over the toes, to the sole */
static Vec3 foot_part(Vec3 sat, Vec3 stands, Vec3 fwd, float share) {
    const float a_m = vec3_dot(sat, fwd), z_m = vec3_dot(stands, fwd);
    const float from_rad = atan2f(sat.z, a_m) - (sat.z > 0 ? TAU_F : 0),
                to_rad = atan2f(stands.z, z_m);
    const float rad = lerpf(from_rad, to_rad, share);
    const float long_m = lerpf(hypotf(a_m, sat.z), hypotf(z_m, stands.z), share);
    const Vec3 aside = vec3_lerp(vec3_sub(sat, vec3_scale(fwd, a_m)),
                                 vec3_sub(stands, vec3_scale(fwd, z_m)), share);
    const Vec3 ahead = vec3_scale(fwd, long_m * cosf(rad));
    return (Vec3){ ahead.x + aside.x, ahead.y + aside.y, long_m * sinf(rad) };
}

static void rise_leg(const DuelOpening *opening, Skeleton *body, const Skeleton *to, int32_t side) {
    const Skeleton *sat = &opening->sat;
    const float share = shape_smooth(STEP[side].from, STEP[side].to, risen(opening));
    const Joint hip = joint_of(JOINT_HIP, side), knee = joint_of(JOINT_KNEE, side),
                ankle = joint_of(JOINT_ANKLE, side);
    const Vec3 fwd = vec3_norm((Vec3){ body->pelvis.fwd.x, body->pelvis.fwd.y, 0 });
    Vec3 *joint = body->joint;
    joint[ankle] = vec3_lerp(sat->joint[ankle], to->joint[ankle], share);
    joint[ankle].z += FOOT_UP_M * sinf(PI_F * share);
    for (Joint part = JOINT_BALL; part <= JOINT_TOE; part += SIDE_COUNT) {
        const Joint at = joint_of(part, side);
        joint[at] = vec3_add(joint[ankle],
                             foot_part(vec3_sub(sat->joint[at], sat->joint[ankle]),
                                       vec3_sub(to->joint[at], to->joint[ankle]), fwd, share));
    }
    const Vec3 bends = vec3_lerp(vec3_sub(sat->joint[knee], sat->joint[hip]),
                                 vec3_sub(to->joint[knee], to->joint[hip]), share);
    joint[knee] = limb_middle_joint(joint[hip], joint[ankle], (LimbLengths){ THIGH_M, SHANK_M },
                                    vec3_add(bends, vec3_scale(fwd, share * (1 - share))));
}

void duel_opening_body_between(const Skeleton *sat, const Skeleton *stands, float share,
                               Skeleton *body) {
    const DuelOpening at = { .time_s = LETS_GO_AT_S + share * RISES_S, .sat = *sat };
    rise_trunk(&at, body, stands);
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        rise_leg(&at, body, stands, side);
    }
}

/* exactly along fwd, the edge as near to `edge` as that allows */
static BodyAxes along(Vec3 fwd, Vec3 edge) {
    const Vec3 left = vec3_cross(edge, fwd);
    return body_axes_from(left, vec3_cross(fwd, left));
}

/* It goes up with her hips, clear of her knees, and round before her into the sash. */
static Sheath into_sash(const DuelOpening *opening, const Skeleton *body, const Sheath *worn) {
    const float share = shape_smooth(SASH_FROM, SASH_TO, risen(opening));
    const float lifted = shape_smooth(0, SASH_FROM, risen(opening)) * (1 - share);
    const Vec3 hips = body->joint[JOINT_PELVIS];
    Vec3 mouth =
        vec3_lerp(opening->lap.mouth, within(&body->pelvis, vec3_sub(worn->mouth, hips)), share);
    mouth.x += CLEARS_HER_M * sinf(PI_F * share);
    mouth.z += LIFTS_M * lifted;
    const Vec3 to_tip = vec3_lerp(opening->lap.to_tip, within(&body->pelvis, worn->to_tip), share);
    return (Sheath){ vec3_add(hips, body_axes_vector(&body->pelvis, mouth)),
                     vec3_norm(body_axes_vector(&body->pelvis, to_tip)) };
}

static void set_channel(HeroSword *sword, SwordChannel which, float to) {
    sword->channel[which] = to;
    sword->rate[which] = 0;
}

/* In its sheath from her lap into her sash, out along it, and then to where the fight has it. */
static KatanaPose move_sword(const DuelOpening *opening, const HerParts *her, const Fighter *she) {
    const float t = opening->time_s;
    const float lowers = shape_smooth(0, LOWERS_IN_S, t - DRAWS_AT_S - DRAWS_IN_S);
    const float there = shape_smooth(0, HAND_GOES_S, t - LETS_GO_AT_S);
    const float flat = shape_smooth(0, TURNS_IN_S, t - TURNS_AT_S) * (1 - lowers);
    const float out_m = BLADE_M * shape_smooth(0, DRAWS_IN_S, t - DRAWS_AT_S);
    HeroSword *sword = her->sword;
    set_channel(sword, SWORD_SHEATH_TURN, flat);
    /* a hand is on it: else it would be shown as she wears it when she walks */
    set_channel(sword, SWORD_LEFT_MOUTH, lerpf(1, sword->channel[SWORD_LEFT_MOUTH], lowers));
    set_channel(sword, SWORD_RIGHT, there);
    hero_sword_follow(sword, her->body, she->sword.pose.guard, &she->sword.pose.axes, false);
    const Sheath worn = sword->sheath;
    sword->sheath = into_sash(opening, her->body, &worn);
    const Vec3 edge = body_axes_vector(&her->body->pelvis, vec3_lerp(EDGE_WORN, EDGE_FLAT, flat));
    const Vec3 fwd = sword->sheath.to_tip;
    KatanaPose pose = { vec3_sub(sword->sheath.mouth, vec3_scale(fwd, out_m)), along(fwd, edge) };
    const KatanaPose *to = &she->sword.pose;
    pose.guard = vec3_add(vec3_lerp(pose.guard, to->guard, lowers),
                          vec3_scale(her->body->chest.fwd, SWINGS_AHEAD_M * sinf(PI_F * lowers)));
    pose.axes = turned_between(&pose.axes, &to->axes, lowers, 0);
    sword->axes = pose.axes;
    sword->sweep.base = pose.guard;
    sword->sweep.tip = vec3_add(pose.guard, vec3_scale(pose.axes.fwd, BLADE_M));
    sword->sweep.edge = pose.axes.up;
    return pose;
}

typedef struct { /* where a hand goes: the middle of the fist; so far it is there, and so far it is
                  * already the hand of the fight */
    Vec3 palm;
    float there, is_hers;
} Reach;

static Vec3 palm_of(const Skeleton *body, int32_t side) {
    return vec3_lerp(body->joint[joint_of(JOINT_WRIST, side)],
                     body->joint[joint_of(JOINT_HAND, side)], 0.5f);
}

static void move_arm(const Skeleton *sat, Skeleton *body, const Skeleton *to, int32_t side,
                     Reach reach) {
    const Joint shoulder = joint_of(JOINT_SHOULDER, side), elbow = joint_of(JOINT_ELBOW, side),
                wrist = joint_of(JOINT_WRIST, side), hand = joint_of(JOINT_HAND, side);
    Vec3 *joint = body->joint;
    const Vec3 arm = vec3_norm(vec3_sub(reach.palm, joint[shoulder]));
    const Vec3 fingers = vec3_norm(vec3_lerp(
        vec3_lerp(vec3_norm(vec3_sub(sat->joint[hand], sat->joint[wrist])), arm, reach.there),
        vec3_norm(vec3_sub(to->joint[hand], to->joint[wrist])), reach.is_hers));
    const Vec3 there = vec3_sub(reach.palm, vec3_scale(fingers, PALM_M));
    const Vec3 ahead = vec3_scale(body->chest.fwd, HAND_AHEAD_M * sinf(PI_F * reach.there));
    const Vec3 off = vec3_sub(vec3_add(vec3_lerp(sat->joint[wrist], there, reach.there), ahead),
                              joint[shoulder]);
    const float far_m = fminf(vec3_len(off), 0.995f * (UPPER_ARM_M + FOREARM_M));
    const Vec3 hangs = body_axes_vector(
        &body->chest, (Vec3){ -0.10f, 0.20f * side_sign(side), -0.20f }); /* out, down and back */
    const Vec3 pole =
        vec3_lerp(vec3_lerp(vec3_sub(sat->joint[elbow], sat->joint[shoulder]), hangs, reach.there),
                  vec3_sub(to->joint[elbow], to->joint[shoulder]), reach.is_hers);
    joint[wrist] = vec3_add(joint[shoulder], vec3_scale(vec3_norm(off), far_m));
    joint[elbow] = limb_middle_joint(joint[shoulder], joint[wrist],
                                     (LimbLengths){ UPPER_ARM_M, FOREARM_M }, pole);
    joint[hand] = vec3_add(joint[wrist], vec3_scale(fingers, HAND_M));
}

static Vec3 grip_of(const KatanaPose *sword) {
    return vec3_sub(sword->guard, vec3_scale(sword->axes.fwd, RIGHT_GRIP_M));
}

/* Her right hand has the hilt from the moment it is there, as the hand of the fight has it in the
 * end; what her arm cannot reach the sword gives way. Her left one goes to the sheath. */
static void move_arms(const DuelOpening *opening, const HerParts *her, const KatanaPose *sword,
                      const Fighter *she) {
    const Sheath *sheath = &her->sword->sheath;
    const float t = opening->time_s;
    const float there = shape_smooth(0, HAND_GOES_S, t - LETS_GO_AT_S),
                lowers = shape_smooth(0, LOWERS_IN_S, t - DRAWS_AT_S - DRAWS_IN_S);
    const Vec3 fights = vec3_sub(palm_of(&she->body, SIDE_RIGHT), grip_of(&she->sword.pose));
    const Vec3 hilt = vec3_add(grip_of(sword), vec3_scale(fights, lowers));
    const Vec3 mouth = vec3_add(sheath->mouth, vec3_scale(sheath->to_tip, ON_SHEATH_M));
    const Vec3 left = vec3_lerp(mouth, palm_of(&she->body, SIDE_LEFT), lowers);
    move_arm(&opening->sat, her->body, &she->body, SIDE_RIGHT, (Reach){ hilt, there, lowers });
    move_arm(&opening->sat, her->body, &she->body, SIDE_LEFT, (Reach){ left, there, lowers });
    const Vec3 gives =
        there < 1 ? (Vec3){ 0, 0, 0 } : vec3_sub(palm_of(her->body, SIDE_RIGHT), hilt);
    her->sword->sweep.base = vec3_add(her->sword->sweep.base, gives);
    her->sword->sweep.tip = vec3_add(her->sword->sweep.tip, gives);
    let_hands_go(her, 1 - there);
}

/* out of what they did while she sat; meanwhile they turn with her arms */
static void let_hands_go(const HerParts *her, float left) {
    HeroSit *sit = her->sit;
    sit->hands_left = left;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Vec3 *joint = her->body->joint;
        const Vec3 fingers = vec3_norm(
            vec3_sub(joint[joint_of(JOINT_HAND, side)], joint[joint_of(JOINT_WRIST, side)]));
        sit->hand_prev[side] = sit->hand[side];
        sit->hand[side].axes = along(fingers, sit->hand[side].axes.up);
    }
}
