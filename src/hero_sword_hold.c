#include "hero_sword_hold.h"

#include <math.h>

#include "clock.h"
#include "rotation.h"
#include "sword_room.h"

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
/* The slope she stands on, over so far each way: the length of her lunge. A low cut goes along it
 * up to 20 degrees; on a steeper one her arms and knees would not take the hilt there. */
#define FEELS_SLOPE_M 0.5f
#define FOLLOWS_SLOPE 0.364f
/* In a thing it could not cut through the blade sticks for STUCK_S. It comes free at once when she
 * walks or turns away from it: when her hands would have to be so far from where they were. Her
 * arms reach that far from wherever she cuts. */
#define STUCK_S 0.4f
#define STUCK_GIVES_M 0.25f
#define STICKS_FROM_J 5.0f
/* At the end of that she draws it back out of the kerf, the way it went in: 7 cm at 10 m/s^2. */
#define PULL_S 0.12f
#define PULL_MPS2 10.0f
/* Thrown back, the blade swings round her hands: her arms, three times as heavy as what they hold,
 * take up most of the speed of the hilt. */
#define HILT_KEEPS 0.25f
#define RAISE_RADPS 5.0f    /* the point, on guard before something solid */
#define IN_IT_M 0.005f      /* a blow that begins so deep in something ends there */
#define LEAST_BLOW_J 0.5f   /* a blade slower than that moves nothing, */
#define LEAST_TOUCH_J 1e-3f /* and one slower than that stands still */
#define LIFT_ROUNDS 4       /* the hilt may be pressed down again off a shoulder above it */
#define REACH_ROUNDS 4      /* pulls towards one shoulder, then the other */
/* the elbows hang down and a little out when the arms are held out in front */
static const Vec3 ELBOWS_TO = { 0, 0.45f, -1 };

typedef struct {
    Vec3 palm;    /* where it should be */
    float weight; /* 0 the walking arm .. 1 there */
} Grasp;

typedef struct { /* in her hands: how the sword went on in a step */
    Vec3 way, turn;
} Went;

static void find_room(HeroSword *sword, const Skeleton *body, const Colliders *colliders);
static void raise_point(HeroSword *sword, const Skeleton *body, const Colliders *colliders,
                        float dt_s);
static SwordHold hold_wanted(const HeroSword *sword, const Skeleton *body);
static SwordHold hold_in_line(const HeroSword *sword, const Skeleton *body);
static SwordGround ground_under(const Skeleton *body, const Terrain *terrain);
static Sheath sheath_now(const HeroSword *sword, const Skeleton *body);
static void start_from_what_is_held(HeroSword *sword, const SwordHold *wanted, float dt_s);
static Vec3 vec3_kicked(const HeroSword *sword, Vec3 way, Vec3 rate);
static Vec3 vec3_left_over(const HeroSword *sword, Vec3 at_first, Vec3 rate);
static BodyAxes axes_along(Vec3 blade, Vec3 edge);
static BodyAxes axes_turned(const BodyAxes *axes, Vec3 rotation);
static Vec3 against(const BodyAxes *axes, Vec3 v);
static BodyAxes axes_against(const BodyAxes *frame, const BodyAxes *axes);
static BodyAxes axes_from_within(const BodyAxes *frame, const BodyAxes *axes);
static void set_in_world(HeroSword *sword, const Skeleton *body);
static void place(HeroSword *sword, const Skeleton *body, Vec3 base);
static void lift_off_the_ground(HeroSword *sword, const Skeleton *body, const Terrain *terrain);
static Vec3 pull_into_reach(const HeroSword *sword, const Skeleton *body, Vec3 base);
static void stay_stuck(HeroSword *sword, const Skeleton *body, float dt_s);
static void note_held(HeroSword *sword, const Skeleton *body);
static BladeWay way_of_step(const HeroSword *sword, float dt_s);
static bool is_in_blow(const HeroSword *sword, float dt_s);
static void note_sweep(HeroSword *sword, const BladeWay *way, bool in_blow);
static void note_trail(HeroSword *sword);
static void meet_things(HeroSword *sword, const Skeleton *body, BladeWay *way,
                        const SwordSurroundings *around);
static void throw_back(HeroSword *sword, const Skeleton *body, const BladeWay *way,
                       const Went *went);
static void keep_above(Bodies *b, BodyId id, const Terrain *terrain);
static bool arms_meet(HeroSword *sword, const Skeleton *body, BladeWay *way,
                      const Colliders *colliders);
static void set_back(HeroSword *sword, const Skeleton *body, BladeWay *way, float share);
static void let_go_on(HeroSword *sword, Vec3 by, Vec3 turn);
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

void hero_sword_hold(HeroSword *sword, Skeleton *body, const SwordSurroundings *around,
                     float dt_s) {
    sword->ground = ground_under(body, around->terrain);
    if (sword->begun) {
        find_room(sword, body, around->colliders);
    }
    raise_point(sword, body, around->colliders, dt_s);
    const SwordHold wanted = hold_wanted(sword, body);
    if (sword->begun) {
        start_from_what_is_held(sword, &wanted, dt_s);
    }
    sword->held_before = sword->held;
    sword->prev_axes = sword->axes;
    sword->prev_sheath = sword->sheath;
    sword->sweep.prev_base = sword->sweep.base;
    sword->sweep.prev_tip = sword->sweep.tip;
    if (sword->stuck_s > 0) {
        stay_stuck(sword, body, dt_s);
    } else {
        sword->held.base =
            vec3_add(wanted.base, vec3_left_over(sword, sword->way, sword->way_rate));
        sword->held.axes =
            axes_turned(&wanted.axes, vec3_left_over(sword, sword->turn, sword->turn_rate));
        set_in_world(sword, body);
        lift_off_the_ground(sword, body, around->terrain);
    }
    BladeWay way = way_of_step(sword, dt_s);
    const bool in_blow = is_in_blow(sword, dt_s);
    note_sweep(sword, &way, in_blow);
    sword->cut.count = 0;
    sword->cut.energy_j = 0;
    sword->steps_since_strike += sword->steps_since_strike < SWORD_TRAIL_STEPS;
    if (in_blow && way.energy_j > LEAST_TOUCH_J) {
        blade_way_through(&way, &(BladeLine){ sword->sweep.prev_base, sword->sweep.prev_tip },
                          &(BladeLine){ sword->sweep.base, sword->sweep.tip });
        meet_things(sword, body, &way, around);
        if (sword->sweep.cutting) {
            cut_along(&sword->cut, &way);
        }
    }
    note_trail(sword);
    put_hands(sword, body);
}

void hero_sword_follow(HeroSword *sword, const Skeleton *body, Vec3 guard, const BodyAxes *axes,
                       bool flashes) {
    SwordSweep *sweep = &sword->sweep;
    sword->prev_axes = sword->axes;
    sword->prev_sheath = sword->sheath;
    sweep->prev_base = sweep->base;
    sweep->prev_tip = sweep->tip;
    sword->axes = *axes;
    sword->sheath = sheath_now(sword, body);
    sweep->base = guard;
    sweep->tip = vec3_add(guard, vec3_scale(axes->fwd, BLADE_M));
    sweep->edge = axes->up;
    sweep->cutting = false;
    sweep->tip_mps = vec3_len(vec3_sub(sweep->tip, sweep->prev_tip)) / SIM_DT_S;
    sword->cut.count = 0;
    note_trail(sword);
    sword->trail_mps[sword->trail_head] = sweep->tip_mps;
    sword->trail_cuts[sword->trail_head] = flashes;
}

void hero_sword_stick(HeroSword *sword, float had_j) {
    if (had_j < STICKS_FROM_J || sword->blow_is_over) {
        sword->blow_is_over = true;
        return;
    }
    sword->stuck_s = STUCK_S;
    sword->stuck_at = sword->held.base;
}

float hero_sword_turn_s(const HeroSword *sword, SwordMoveId id) {
    const SwordMove *move = &SWORD_MOVES[id];
    if (move->in_line) {
        return 0;
    }
    const float *first = move->keys[0].channel;
    const SwordPlace place = { move->from_deg * RAD_PER_DEG, first[SWORD_ARM] * RAD_PER_DEG,
                               first[SWORD_REACH], first[SWORD_BLADE] * RAD_PER_DEG };
    const SwordHold to = hero_sword_free_hold(place);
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

/* the step before is not kept: the rate is by what the channel changed since */
float hero_sword_channel_at(const HeroSword *sword, int32_t channel, float alpha) {
    return sword->channel[channel] - (1 - alpha) * SIM_DT_S * sword->rate[channel];
}

/* A cut that has no room to begin gives way to one that has. The draw waits until she has walked
 * back as far as the hilt needs. */
static void find_room(HeroSword *sword, const Skeleton *body, const Colliders *colliders) {
    static const SwordMoveId OTHERS[] = { MOVE_FALLING_CUT, MOVE_RISING_CUT };
    if (SWORD_MOVES[sword->move].cut_key == 0 ||
        sword_has_room(sword, body, colliders, sword->move)) {
        return;
    }
    for (int32_t i = 0; i < (int32_t)(sizeof OTHERS / sizeof OTHERS[0]); i++) {
        if (sword_has_room(sword, body, colliders, OTHERS[i])) {
            hero_sword_begin(sword, OTHERS[i], sword->kick * sword->gather_s);
            return;
        }
    }
}

/* On guard close to something solid she holds the point higher, so that the blade is not in it. */
static void raise_point(HeroSword *sword, const Skeleton *body, const Colliders *colliders,
                        float dt_s) {
    if (sword->move != MOVE_GUARD) {
        sword->raised_rad = 0;
        return;
    }
    const float missing_rad = sword_guard_raise(sword, body, colliders) - sword->raised_rad;
    const float most_rad = sword->begun ? PI_F : RAISE_RADPS * dt_s;
    sword->raised_rad += clampf(missing_rad, -most_rad, most_rad);
}

static SwordHold hold_wanted(const HeroSword *sword, const Skeleton *body) {
    const SwordMove *move = &SWORD_MOVES[sword->move];
    const float *channel = sword->channel;
    return move->in_line
               ? hold_in_line(sword, body)
               : hero_sword_move_hold(move,
                                      (SwordPlace){ move->from_deg * RAD_PER_DEG,
                                                    channel[SWORD_ARM], channel[SWORD_REACH],
                                                    channel[SWORD_BLADE] + sword->raised_rad },
                                      &body->chest, &sword->ground);
}

SwordHold hero_sword_move_hold(const SwordMove *move, SwordPlace place, const BodyAxes *chest,
                               const SwordGround *ground) {
    SwordHold hold = hero_sword_free_hold(place);
    if (move->hands_low_m == 0) {
        return hold;
    }
    const Vec3 upright = { 0, 0, 1 }; /* within the frame that lies along the ground */
    const Vec3 fwd = vec3_cross((Vec3){ chest->left.x, chest->left.y, 0 }, ground->up);
    const BodyAxes level = body_axes_from(vec3_cross(ground->up, fwd), ground->up);
    const Vec3 blade = hold.axes.fwd, palm = vec3_sub(hold.base, vec3_scale(blade, RIGHT_GRIP_M));
    const float across = sqrtf(1 - move->point_low * move->point_low);
    const Vec3 hangs = vec3_sub(vec3_scale(blade, across), vec3_scale(upright, move->point_low));
    hold.axes = axes_along(hangs, hold.axes.up);
    const Vec3 low = vec3_sub(palm, vec3_scale(upright, move->hands_low_m - ground->nearer_m));
    const BodyAxes axes = axes_from_within(&level, &hold.axes);
    const Vec3 base = vec3_add(low, vec3_scale(hangs, RIGHT_GRIP_M));
    return (SwordHold){ against(chest, body_axes_vector(&level, base)),
                        axes_against(chest, &axes) };
}

static SwordGround ground_under(const Skeleton *body, const Terrain *terrain) {
    const Vec3 at = body->joint[JOINT_PELVIS];
    const float per_m = 1 / (2 * FEELS_SLOPE_M);
    Vec2 slope = { (terrain_height(terrain, at.x + FEELS_SLOPE_M, at.y) -
                    terrain_height(terrain, at.x - FEELS_SLOPE_M, at.y)) *
                       per_m,
                   (terrain_height(terrain, at.x, at.y + FEELS_SLOPE_M) -
                    terrain_height(terrain, at.x, at.y - FEELS_SLOPE_M)) *
                       per_m };
    slope = vec2_scale(slope, fminf(1, FOLLOWS_SLOPE / fmaxf(vec2_len(slope), 1e-6f)));
    const Vec3 up = vec3_norm((Vec3){ -slope.x, -slope.y, 1 });
    const Vec3 soil = { at.x, at.y, terrain_height(terrain, at.x, at.y) };
    const Vec3 shoulders = vec3_sub(hero_shoulders_middle(body), soil);
    return (SwordGround){ up, shoulders.z - vec3_dot(shoulders, up) };
}

SwordHold hero_sword_free_hold(SwordPlace place) {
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
    return (SwordHold){ against(&body->chest, vec3_sub(base, hero_shoulders_middle(body))),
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

Vec3 hero_shoulders_middle(const Skeleton *body) {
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
        vec3_add(hero_shoulders_middle(body), body_axes_vector(&body->chest, sword->held.base));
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

/* The blade stays where it is in the world, and her hands on it, while she does not go away. */
static void stay_stuck(HeroSword *sword, const Skeleton *body, float dt_s) {
    const float pulled_mps = PULL_MPS2 * fmaxf(PULL_S - sword->stuck_s, 0);
    const Vec3 back = vec3_scale(sword->axes.up, -pulled_mps * dt_s);
    sword->sweep.base = vec3_add(sword->sweep.base, back);
    sword->sweep.tip = vec3_add(sword->sweep.tip, back);
    note_held(sword, body);
    sword->sheath = sheath_now(sword, body);
    const bool she_left = vec3_len(vec3_sub(sword->held.base, sword->stuck_at)) > STUCK_GIVES_M;
    if (she_left || sword->held.base.x < 0) { /* she cannot hold it behind her either */
        sword->stuck_s = 0;
        sword->blow_is_over = true;
    }
}

/* how she holds the sword that is in the world, wherever that is */
static void note_held(HeroSword *sword, const Skeleton *body) {
    sword->held.base =
        against(&body->chest, vec3_sub(sword->sweep.base, hero_shoulders_middle(body)));
    sword->held.axes = axes_against(&body->chest, &sword->axes);
}

static BladeWay way_of_step(const HeroSword *sword, float dt_s) {
    const SwordSweep *sweep = &sword->sweep;
    BladeWay way = { .dt_s = dt_s,
                     .edge_from = sword->prev_axes.up,
                     .edge_to = sword->axes.up,
                     .vel_base = vec3_scale(vec3_sub(sweep->base, sweep->prev_base), 1 / dt_s),
                     .vel_tip = vec3_scale(vec3_sub(sweep->tip, sweep->prev_tip), 1 / dt_s) };
    way.energy_j = fminf(sword_energy_j(way.vel_base, way.vel_tip), BLOW_MAX_J);
    return way;
}

static bool is_in_blow(const HeroSword *sword, float dt_s) {
    const SwordMove *move = &SWORD_MOVES[sword->move];
    return move->cut_key > 0 && sword->stuck_s == 0 && !sword->blow_is_over &&
           sword->time_s > move->keys[move->cut_key - 1].at_s &&
           sword->time_s < move->keys[move->cut_key].at_s + dt_s;
}

static void note_sweep(HeroSword *sword, const BladeWay *way, bool in_blow) {
    SwordSweep *sweep = &sword->sweep;
    sweep->tip_mps = vec3_len(way->vel_tip);
    sweep->energy_j = sword_energy_j(way->vel_base, way->vel_tip);
    /* while she still raises it, or turns against the cut, the back of the blade goes first */
    sweep->cutting = in_blow && vec3_dot(way->vel_tip, sweep->edge) > 0;
    if (sword->begun && SWORD_MOVES[sword->move].cut_key > 0) {
        sword->best_tip_mps = 0;
    }
    if (sweep->cutting) {
        sword->best_tip_mps = fmaxf(sword->best_tip_mps, sweep->tip_mps);
    }
}

static void note_trail(HeroSword *sword) {
    const SwordSweep *sweep = &sword->sweep;
    sword->trail_head = (sword->trail_head + 1) % SWORD_TRAIL_STEPS;
    sword->trail[sword->trail_head][0] = sweep->base;
    sword->trail[sword->trail_head][1] = sweep->tip;
    sword->trail_mps[sword->trail_head] = SWORD_MOVES[sword->move].in_line ? 0 : sweep->tip_mps;
    sword->trail_cuts[sword->trail_head] = sweep->cutting;
}

/* What is in the way stops the blade, slows it or throws it back. `way` then ends where the blade
 * does and holds the energy that is left. */
static void meet_things(HeroSword *sword, const Skeleton *body, BladeWay *way,
                        const SwordSurroundings *around) {
    const Went went = { vec3_sub(sword->held.base, sword->held_before.base),
                        rotation_between(&sword->held_before.axes, &sword->held.axes) };
    const bool arms_stop = arms_meet(sword, body, way, around->colliders);
    Bodies *bodies = way->energy_j > LEAST_BLOW_J ? around->bodies : NULL;
    const BladeStrike strike = blade_strike(way, sword->inside, around->colliders, bodies);
    sword->inside = strike.inside;
    if (arms_stop) {
        sword->blow_is_over = true;
        let_go_on(sword, (Vec3){ 0, 0, 0 }, (Vec3){ 0, 0, 0 });
    }
    if (strike.kind == STRIKE_NONE) {
        return;
    }
    sword->last_strike = strike;
    sword->steps_since_strike = 0;
    const float had_j = way->energy_j;
    way->energy_j = clampf(had_j - strike.energy_j, 0, had_j);
    set_back(sword, body, way, strike.share);
    if (strike.kind == STRIKE_STUCK) {
        hero_sword_stick(sword, had_j);
    } else if (strike.kind == STRIKE_THROWN) {
        throw_back(sword, body, way, &went);
    } else {
        if (strike.body != BODY_NONE) {
            keep_above(bodies, strike.body, around->terrain);
        }
        /* the rest of the step is lost, and the next one is slower */
        sword->time_s -= (1 - strike.share) * way->dt_s * sword->pace;
        sword->pace *= strike.speed_left;
    }
}

/* She takes it back from the speed it has: what it had, and the change by the blow. */
static void throw_back(HeroSword *sword, const Skeleton *body, const BladeWay *way,
                       const Went *went) {
    const BladeStrike *strike = &sword->last_strike;
    const Vec3 base_mps = vec3_sub(strike->vel_base, way->vel_base);
    const Vec3 tip_mps = vec3_sub(strike->vel_tip, way->vel_tip);
    const Vec3 radps =
        vec3_scale(vec3_cross(sword->axes.fwd, vec3_sub(tip_mps, base_mps)), 1 / BLADE_M);
    const Vec3 base_by = against(&body->chest, vec3_scale(base_mps, way->dt_s));
    const Vec3 turn_by = against(&body->chest, vec3_scale(radps, way->dt_s));
    sword->blow_is_over = true;
    let_go_on(sword, vec3_scale(vec3_add(went->way, base_by), HILT_KEEPS),
              vec3_add(went->turn, turn_by));
}

/* it flew on for the rest of the step, and knows nothing of the ground */
static void keep_above(Bodies *b, BodyId id, const Terrain *terrain) {
    const float ground_m = terrain_height(terrain, b->pos_x[id], b->pos_y[id]);
    b->pos_z[id] = fmaxf(b->pos_z[id], ground_m + b->radius_m[id]);
}

/* Her arms and the hilt end a blow where they run into something: the line from between her
 * shoulders to the guard cannot cut. `way` then ends there. */
static bool arms_meet(HeroSword *sword, const Skeleton *body, BladeWay *way,
                      const Colliders *colliders) {
    const Vec3 from = hero_shoulders_middle(body);
    const SwordSweep *sweep = &sword->sweep;
    if (sword->inside == COLLIDER_NONE &&
        (blade_gap_m(&way->line[0], colliders) < -IN_IT_M ||
         blade_gap_m(&(BladeLine){ from, sweep->prev_base }, colliders) < -IN_IT_M)) {
        set_back(sword, body, way, 0); /* no room */
        return true;
    }
    BladeWay arms = { .vel_tip = way->vel_base, .energy_j = way->energy_j, .dt_s = way->dt_s };
    blade_way_through(&arms, &(BladeLine){ from, sword->sweep.prev_base },
                      &(BladeLine){ from, sword->sweep.base });
    const BladeStrike strike = blade_strike(&arms, COLLIDER_NONE, colliders, NULL);
    if (strike.kind != STRIKE_NONE) {
        set_back(sword, body, way, strike.share);
    }
    return strike.kind != STRIKE_NONE;
}

/* as if in this step it had come to where it is held now by this way and this turn: the next move
 * begins with that speed */
static void let_go_on(HeroSword *sword, Vec3 by, Vec3 turn) {
    sword->held_before.base = vec3_sub(sword->held.base, by);
    sword->held_before.axes = axes_turned(&sword->held.axes, vec3_scale(turn, -1));
}

/* the sword as it was at `share` of the step */
static void set_back(HeroSword *sword, const Skeleton *body, BladeWay *way, float share) {
    SwordSweep *sweep = &sword->sweep;
    const BladeLine from = way->line[0];
    const BladeLine at = blade_line_between(&from, &way->line[CUT_PIECES], share);
    const Vec3 edge = vec3_lerp(sword->prev_axes.up, sword->axes.up, share);
    sword->axes = axes_along(vec3_norm(vec3_sub(at.tip, at.base)), edge);
    sweep->base = at.base;
    sweep->tip = vec3_add(at.base, vec3_scale(sword->axes.fwd, BLADE_M));
    sweep->edge = way->edge_to = sword->axes.up;
    blade_way_through(way, &from, &(BladeLine){ sweep->base, sweep->tip });
    note_held(sword, body);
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
