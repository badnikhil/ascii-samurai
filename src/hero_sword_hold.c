#include "hero_sword_hold.h"

#include <math.h>

#include "rotation.h"

/* the sheath in her sash at the left hip, (forward, left, up) from the pelvis, turning with it: as
 * she wears it, and drawn back and laid flat for the draw */
static const Sheath SHEATH_WORN = { { 0.10f, 0.150f, 0.185f }, { -0.779f, 0.120f, -0.616f } };
static const Sheath SHEATH_FLAT = { { -0.08f, 0.170f, 0.185f }, { -0.870f, 0.480f, -0.113f } };
static const Vec3 EDGE_WORN = { 0, 0, 1 }; /* a katana is worn edge up */
static const Vec3 EDGE_FLAT = { 0.48f, 0.87f, 0 };

/* where the hands are on the hilt, behind the guard */
#define RIGHT_GRIP_M 0.055f
#define LEFT_GRIP_M 0.22f
#define PALM_M (0.5f * HAND_M) /* the middle of the fist from the wrist */
#define ARM_REACH_M (0.995f * (UPPER_ARM_M + FOREARM_M) + PALM_M)
#define ARM_FOLDED_M (1.05f * (UPPER_ARM_M - FOREARM_M)) /* shoulder to wrist at the least */
/* a palm passes the shoulder no nearer than this: with the arm folded further the elbow whips */
#define ARM_NEAR_M (1.15f * ARM_FOLDED_M + PALM_M)
/* The blade is not brought faster than this to where a cut begins, its tip at some 12 m/s: a cut
 * looks fast against that. Rolling the edge over is a turn of the wrists alone. */
#define SWING_MAX_RADPS 13.0f
#define TURN_MAX_RADPS 18.0f
#define HAND_AHEAD_M 0.2f
#define TIP_ABOVE_GROUND_M 0.01f
#define LIFT_ROUNDS 4  /* the hilt may be pressed down again off a shoulder above it */
#define REACH_ROUNDS 4 /* pulls towards one shoulder, then the other */
/* the elbows hang down and a little out when the arms are held out in front */
static const Vec3 ELBOWS_TO = { 0, 0.45f, -1 };

typedef struct { /* in the plane of a cut: hero_sword_moves.h */
    float from_rad, arm_rad, reach_m, blade_rad;
} SwordPlace;

typedef struct {
    Vec3 palm;    /* where it should be */
    float weight; /* 0 the walking arm .. 1 there */
} Grasp;

static SwordHold hold_wanted(const HeroSword *sword, const Skeleton *body);
static SwordHold free_hold(SwordPlace place);
static SwordHold hold_in_line(const HeroSword *sword, const Skeleton *body);
static Sheath sheath_now(const HeroSword *sword, const Skeleton *body);
static void start_from_what_is_held(HeroSword *sword, const SwordHold *wanted, float dt_s);
static Vec3 vec3_kicked(const HeroSword *sword, Vec3 way, Vec3 rate);
static Vec3 vec3_left_over(const HeroSword *sword, Vec3 at_first, Vec3 rate);
static BodyAxes axes_along(Vec3 blade, Vec3 edge);
static BodyAxes axes_turned(const BodyAxes *axes, Vec3 rotation);
static Vec3 shoulders_middle(const Skeleton *body);
static Vec3 against(const BodyAxes *axes, Vec3 v);
static BodyAxes axes_against(const BodyAxes *frame, const BodyAxes *axes);
static BodyAxes axes_from_within(const BodyAxes *frame, const BodyAxes *axes);
static void set_in_world(HeroSword *sword, const Skeleton *body);
static void place(HeroSword *sword, const Skeleton *body, Vec3 base);
static void lift_off_the_ground(HeroSword *sword, const Skeleton *body, const Terrain *terrain);
static Vec3 pull_into_reach(const HeroSword *sword, const Skeleton *body, Vec3 base);
static void note_sweep(HeroSword *sword, float dt_s);
static void put_hands(const HeroSword *sword, Skeleton *body);
static Vec3 round_her(const BodyAxes *chest, Vec3 from, Vec3 to, float share);
static void move_arm(Skeleton *body, int32_t side, Grasp grasp);
static Vec3 elbow_side(const BodyAxes *chest, int32_t side, Vec3 arm);

void hero_sword_lay_in(HeroSword *sword, const Skeleton *body) {
    sword->held = sword->held_before = hold_wanted(sword, body);
    set_in_world(sword, body);
    sword->prev_axes = sword->axes;
    sword->prev_sheath = sword->sheath;
    sword->sweep.prev_base = sword->sweep.base;
    sword->sweep.prev_tip = sword->sweep.tip;
}

void hero_sword_hold(HeroSword *sword, Skeleton *body, const Terrain *terrain, float dt_s) {
    const SwordHold wanted = hold_wanted(sword, body);
    if (sword->begun) {
        start_from_what_is_held(sword, &wanted, dt_s);
    }
    sword->held_before = sword->held;
    sword->held.base = vec3_add(wanted.base, vec3_left_over(sword, sword->way, sword->way_rate));
    sword->held.axes =
        axes_turned(&wanted.axes, vec3_left_over(sword, sword->turn, sword->turn_rate));

    sword->prev_axes = sword->axes;
    sword->prev_sheath = sword->sheath;
    sword->sweep.prev_base = sword->sweep.base;
    sword->sweep.prev_tip = sword->sweep.tip;
    set_in_world(sword, body);
    lift_off_the_ground(sword, body, terrain);
    note_sweep(sword, dt_s);
    put_hands(sword, body);
}

float hero_sword_turn_s(const HeroSword *sword, SwordMoveId id) {
    const SwordMove *move = &SWORD_MOVES[id];
    if (move->in_line) {
        return 0;
    }
    const float *first = move->keys[0].channel;
    const SwordPlace place = { move->from_deg * RAD_PER_DEG, first[SWORD_ARM] * RAD_PER_DEG,
                               first[SWORD_REACH], first[SWORD_BLADE] * RAD_PER_DEG };
    const SwordHold to = free_hold(place);
    const BodyAxes *from = &sword->held.axes;
    const float swing_rad = acosf(clampf(vec3_dot(from->fwd, to.axes.fwd), -1, 1));
    const float turn_rad = vec3_len(rotation_between(from, &to.axes));
    return fmaxf(swing_rad / SWING_MAX_RADPS, turn_rad / TURN_MAX_RADPS);
}

SwordHold hero_sword_at(const HeroSword *sword, float alpha) {
    const SwordSweep *sweep = &sword->sweep;
    const Vec3 edge = vec3_lerp(sword->prev_axes.up, sword->axes.up, alpha);
    const Vec3 fwd = vec3_lerp(sword->prev_axes.fwd, sword->axes.fwd, alpha);
    return (SwordHold){ vec3_lerp(sweep->prev_base, sweep->base, alpha), axes_along(fwd, edge) };
}

Sheath hero_sheath_at(const HeroSword *sword, float alpha) {
    return (Sheath){ vec3_lerp(sword->prev_sheath.mouth, sword->sheath.mouth, alpha),
                     vec3_norm(vec3_lerp(sword->prev_sheath.to_tip, sword->sheath.to_tip, alpha)) };
}

static SwordHold hold_wanted(const HeroSword *sword, const Skeleton *body) {
    const SwordMove *move = &SWORD_MOVES[sword->move];
    const float *channel = sword->channel;
    return move->in_line ? hold_in_line(sword, body)
                         : free_hold((SwordPlace){ move->from_deg * RAD_PER_DEG, channel[SWORD_ARM],
                                                   channel[SWORD_REACH], channel[SWORD_BLADE] });
}

/* against her chest, from the middle between her shoulders */
static SwordHold free_hold(SwordPlace place) {
    const float from_rad = place.from_rad, arm_rad = place.arm_rad, blade_rad = place.blade_rad;
    const Vec3 ahead = { 1, 0, 0 }, side = { 0, -cosf(from_rad), sinf(from_rad) };
    const Vec3 arm = vec3_add(vec3_scale(ahead, cosf(arm_rad)), vec3_scale(side, sinf(arm_rad)));
    const Vec3 blade =
        vec3_add(vec3_scale(ahead, cosf(blade_rad)), vec3_scale(side, sinf(blade_rad)));
    /* the way the blade goes as its angle falls */
    const Vec3 edge =
        vec3_sub(vec3_scale(ahead, sinf(blade_rad)), vec3_scale(side, cosf(blade_rad)));
    const Vec3 palm = vec3_scale(arm, place.reach_m);
    return (SwordHold){ vec3_add(palm, vec3_scale(blade, RIGHT_GRIP_M)), axes_along(blade, edge) };
}

static SwordHold hold_in_line(const HeroSword *sword, const Skeleton *body) {
    const Sheath sheath = sheath_now(sword, body);
    const Vec3 worn = body_axes_vector(&body->pelvis, EDGE_WORN);
    const Vec3 flat = body_axes_vector(&body->pelvis, EDGE_FLAT);
    const Vec3 edge = vec3_lerp(worn, flat, sword->channel[SWORD_SHEATH_TURN]);
    const Vec3 base = vec3_sub(sheath.mouth, vec3_scale(sheath.to_tip, sword->channel[SWORD_OUT]));
    const BodyAxes axes = axes_along(sheath.to_tip, edge);
    return (SwordHold){ against(&body->chest, vec3_sub(base, shoulders_middle(body))),
                        axes_against(&body->chest, &axes) };
}

static Sheath sheath_now(const HeroSword *sword, const Skeleton *body) {
    const float turn = sword->channel[SWORD_SHEATH_TURN];
    const Vec3 mouth = vec3_lerp(SHEATH_WORN.mouth, SHEATH_FLAT.mouth, turn);
    const Vec3 to_tip = vec3_norm(vec3_lerp(SHEATH_WORN.to_tip, SHEATH_FLAT.to_tip, turn));
    return (Sheath){ vec3_add(body->joint[JOINT_PELVIS], body_axes_vector(&body->pelvis, mouth)),
                     body_axes_vector(&body->pelvis, to_tip) };
}

static void start_from_what_is_held(HeroSword *sword, const SwordHold *wanted, float dt_s) {
    const SwordHold *held = &sword->held, *before = &sword->held_before;
    sword->way = vec3_sub(held->base, wanted->base);
    sword->turn = rotation_between(&wanted->axes, &held->axes);
    const Vec3 speed = vec3_scale(vec3_sub(held->base, before->base), 1 / dt_s);
    const Vec3 turning = vec3_scale(rotation_between(&before->axes, &held->axes), 1 / dt_s);
    sword->way_rate = vec3_kicked(sword, sword->way, speed);
    sword->turn_rate = vec3_kicked(sword, sword->turn, turning);
}

static Vec3 vec3_kicked(const HeroSword *sword, Vec3 way, Vec3 rate) {
    const float kick = hero_sword_kick(sword, vec3_dot(way, rate), vec3_dot(way, way));
    return vec3_sub(rate, vec3_scale(way, kick));
}

static Vec3 vec3_left_over(const HeroSword *sword, Vec3 at_first, Vec3 rate) {
    return (Vec3){ hero_sword_left_over(sword, at_first.x, rate.x),
                   hero_sword_left_over(sword, at_first.y, rate.y),
                   hero_sword_left_over(sword, at_first.z, rate.z) };
}

/* exactly along the blade, the edge as near to `edge` as that allows */
static BodyAxes axes_along(Vec3 blade, Vec3 edge) {
    const Vec3 left = vec3_cross(edge, blade);
    return body_axes_from(left, vec3_cross(blade, left));
}

static BodyAxes axes_turned(const BodyAxes *axes, Vec3 rotation) {
    return body_axes_from(rotation_apply(rotation, axes->left), rotation_apply(rotation, axes->up));
}

static Vec3 shoulders_middle(const Skeleton *body) {
    return vec3_lerp(body->joint[JOINT_SHOULDER + SIDE_LEFT],
                     body->joint[JOINT_SHOULDER + SIDE_RIGHT], 0.5f);
}

static Vec3 against(const BodyAxes *axes, Vec3 v) {
    return (Vec3){ vec3_dot(axes->fwd, v), vec3_dot(axes->left, v), vec3_dot(axes->up, v) };
}

static BodyAxes axes_against(const BodyAxes *frame, const BodyAxes *axes) {
    return (BodyAxes){ against(frame, axes->fwd), against(frame, axes->left),
                       against(frame, axes->up) };
}

static BodyAxes axes_from_within(const BodyAxes *frame, const BodyAxes *axes) {
    return body_axes_from(body_axes_vector(frame, axes->left), body_axes_vector(frame, axes->up));
}

static void set_in_world(HeroSword *sword, const Skeleton *body) {
    sword->axes = axes_from_within(&body->chest, &sword->held.axes);
    const Vec3 base =
        vec3_add(shoulders_middle(body), body_axes_vector(&body->chest, sword->held.base));
    place(sword, body, base);
    sword->sheath = sheath_now(sword, body);
}

static void place(HeroSword *sword, const Skeleton *body, Vec3 base) {
    sword->sweep.base = pull_into_reach(sword, body, base);
    sword->sweep.tip = vec3_add(sword->sweep.base, vec3_scale(sword->axes.fwd, BLADE_M));
    sword->sweep.edge = sword->axes.up;
}

/* The moves know only level ground: uphill she holds the sword higher by what is missing. (To tilt
 * the blade instead whips it round when it points straight down.) */
static void lift_off_the_ground(HeroSword *sword, const Skeleton *body, const Terrain *terrain) {
    for (int32_t i = 0; i < LIFT_ROUNDS; i++) {
        const Vec3 tip = sword->sweep.tip;
        const float deep_m = terrain_height(terrain, tip.x, tip.y) + TIP_ABOVE_GROUND_M - tip.z;
        if (deep_m <= 0) {
            return;
        }
        place(sword, body, vec3_add(sword->sweep.base, (Vec3){ 0, 0, deep_m }));
    }
}

/* The hands stay on the hilt and the arms as long as they are: a sword further away than that comes
 * nearer, as far as each hand holds it, and one that passes too close by a shoulder keeps off. */
static Vec3 pull_into_reach(const HeroSword *sword, const Skeleton *body, Vec3 base) {
    const float holds[SIDE_COUNT] = { sword->channel[SWORD_LEFT], sword->channel[SWORD_RIGHT] };
    static const float GRIP_M[SIDE_COUNT] = { LEFT_GRIP_M, RIGHT_GRIP_M };
    for (int32_t i = 0; i < REACH_ROUNDS * SIDE_COUNT; i++) {
        const int32_t side = i % SIDE_COUNT;
        const Vec3 palm = vec3_sub(base, vec3_scale(sword->axes.fwd, GRIP_M[side]));
        const Vec3 arm = vec3_sub(palm, body->joint[JOINT_SHOULDER + side]);
        const float away_m = fmaxf(vec3_len(arm), 1e-6f);
        const float held_m = clampf(away_m, ARM_NEAR_M, ARM_REACH_M);
        const float off = 1 - held_m / away_m; /* above 0 too far, below 0 too near */
        base = vec3_sub(base, vec3_scale(arm, off * clampf(holds[side], 0, 1)));
    }
    return base;
}

static void note_sweep(HeroSword *sword, float dt_s) {
    const SwordMove *move = &SWORD_MOVES[sword->move];
    SwordSweep *sweep = &sword->sweep;
    const Vec3 base_vel = vec3_scale(vec3_sub(sweep->base, sweep->prev_base), 1 / dt_s);
    const Vec3 tip_vel = vec3_scale(vec3_sub(sweep->tip, sweep->prev_tip), 1 / dt_s);
    sweep->tip_mps = vec3_len(tip_vel);
    sweep->energy_j = sword_energy_j(base_vel, tip_vel);
    const bool in_cut = move->cut_key > 0 && sword->time_s > move->keys[move->cut_key - 1].at_s;
    /* while she still raises it, or turns against the cut, the back of the blade goes first */
    const bool edge_leads = vec3_dot(tip_vel, sweep->edge) > 0;
    sweep->cutting = in_cut && edge_leads && sword->time_s < move->keys[move->cut_key].at_s + dt_s;
    if (sword->begun && move->cut_key > 0) {
        sword->best_tip_mps = 0;
    }
    if (sweep->cutting) {
        sword->best_tip_mps = fmaxf(sword->best_tip_mps, sweep->tip_mps);
    }
    sword->trail_head = (sword->trail_head + 1) % SWORD_TRAIL_STEPS;
    sword->trail[sword->trail_head][0] = sweep->base;
    sword->trail[sword->trail_head][1] = sweep->tip;
    sword->trail_mps[sword->trail_head] = move->in_line ? 0 : sweep->tip_mps;
}

float sword_energy_j(Vec3 base_vel, Vec3 tip_vel) {
    const Vec3 com_vel = vec3_lerp(base_vel, tip_vel, SWORD_BALANCE_M / BLADE_M);
    const Vec3 diff_vel = vec3_sub(tip_vel, base_vel);
    const float length_m = BLADE_M + HILT_M;
    const float inertia = SWORD_MASS_KG * length_m * length_m / 12.0f;
    const float omega_sq = vec3_dot(diff_vel, diff_vel) / (BLADE_M * BLADE_M);
    return 0.5f * SWORD_MASS_KG * vec3_dot(com_vel, com_vel) + 0.5f * inertia * omega_sq;
}

static void put_hands(const HeroSword *sword, Skeleton *body) {
    const Vec3 to_tip = sword->axes.fwd, base = sword->sweep.base;
    const Vec3 right = vec3_sub(base, vec3_scale(to_tip, RIGHT_GRIP_M));
    const Vec3 left = vec3_sub(base, vec3_scale(to_tip, LEFT_GRIP_M));
    const float on_hilt = fmaxf(sword->channel[SWORD_LEFT], 0);
    const float on_mouth = fmaxf(sword->channel[SWORD_LEFT_MOUTH], 0);
    move_arm(body, SIDE_RIGHT, (Grasp){ right, sword->channel[SWORD_RIGHT] });
    if (on_hilt + on_mouth > 0) {
        const float share = on_mouth / (on_hilt + on_mouth);
        const Vec3 palm = round_her(&body->chest, left, sword->sheath.mouth, share);
        move_arm(body, SIDE_LEFT, (Grasp){ palm, on_hilt + on_mouth });
    }
}

/* A hand goes from one place to another round in front of her: the straight way can lead past her
 * shoulder, and her elbow would have to whip about. */
static Vec3 round_her(const BodyAxes *chest, Vec3 from, Vec3 to, float share) {
    const float ahead_m = HAND_AHEAD_M * 4 * share * (1 - share);
    return vec3_add(vec3_lerp(from, to, share), vec3_scale(chest->fwd, ahead_m));
}

/* from where the arm is towards the grasp, as far as its weight says */
static void move_arm(Skeleton *body, int32_t side, Grasp grasp) {
    const float weight = clampf(grasp.weight, 0, 1);
    if (weight == 0) {
        return;
    }
    Vec3 *joint = body->joint;
    const Vec3 shoulder = joint[JOINT_SHOULDER + side], was = joint[JOINT_WRIST + side];
    const Vec3 arm = vec3_norm(vec3_sub(grasp.palm, shoulder));
    const Vec3 was_fist = vec3_norm(vec3_sub(joint[JOINT_HAND + side], was));
    const Vec3 was_elbow = vec3_sub(joint[JOINT_ELBOW + side], shoulder);
    const Vec3 fist = vec3_norm(vec3_lerp(was_fist, arm, weight));
    const Vec3 there = vec3_sub(grasp.palm, vec3_scale(arm, PALM_M));
    /* on its way the hilt may pass close by her shoulder or just out of reach: then the fist gives
     * way for a moment, not the bones */
    const Vec3 way = vec3_sub(round_her(&body->chest, was, there, weight), shoulder);
    const Vec3 now = vec3_norm(way);
    const float away_m = clampf(vec3_len(way), ARM_FOLDED_M, ARM_REACH_M - PALM_M);
    const Vec3 wrist = vec3_add(shoulder, vec3_scale(now, away_m));
    const Vec3 elbow = vec3_lerp(vec3_norm(was_elbow), elbow_side(&body->chest, side, now), weight);
    joint[JOINT_ELBOW + side] =
        limb_middle_joint(shoulder, wrist, (LimbLengths){ UPPER_ARM_M, FOREARM_M }, elbow);
    joint[JOINT_WRIST + side] = wrist;
    joint[JOINT_HAND + side] = vec3_add(wrist, vec3_scale(fist, HAND_M));
}

/* ELBOWS_TO goes round with the arm as it is raised or swung from straight ahead: down for an arm
 * in front, back for one that hangs, forward for one above her head. */
static Vec3 elbow_side(const BodyAxes *chest, int32_t side, Vec3 arm) {
    const Vec3 way = against(chest, arm);
    const Vec3 to = { ELBOWS_TO.x, ELBOWS_TO.y * side_sign(side), ELBOWS_TO.z };
    const Vec3 half = { 1 + way.x, way.y, way.z };
    const float along = vec3_dot(way, to) / fmaxf(1 + way.x, 0.05f);
    return body_axes_vector(chest, vec3_norm(vec3_sub(to, vec3_scale(half, along))));
}
