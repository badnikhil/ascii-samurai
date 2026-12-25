#include "fighter.h"

#include <string.h>

#include "clock.h"
#include "fnv.h"
#include "hero_shape.h"
#include "physics_constants.h"
#include "rotation.h"

#define HER_ARM_M (UPPER_ARM_M + FOREARM_M + 0.5f * HAND_M)
#define ARM_MOST 0.985f /* of its length: never quite straight */
#define ARM_LEAST 0.38f /* folded: the elbow at some 135 degrees */
#define HER_SWORD_KG 1.1f
#define HANDS_KG 1.0f      /* both, with what of the forearms goes along */
#define HANDS_BACK_M 0.14f /* behind the guard, on average */
#define HANDS_RADPS 38.0f  /* how stiff the arms are: of the springs that pull at the hilt */
#define HANDS_MPS2 170.0f  /* and what they can do at most */
#define HANDS_MOST_MPS 7.5f
#define TURNS_RADPS2 420.0f
#define ROLL_KGM2 0.012f
#define LEGEND_KG 1e5f
#define PRESSED_PER_S 40.0f
#define LOOSE_RADPS 30.0f /* the grip of one hand in a fall */
#define LOOSE_MPS2 260.0f
#define ARMS_PASS_ON_N 1400.0f
#define FACE_RADPS 9.0f
#define FACE_MOST_RADPS 4.5f
#define CHEST_RADPS 17.0f
#define CHEST_MOST_RAD 0.85f
#define LEAN_RADPS 11.0f
#define LEAN_MOST 0.55f
#define HIPS_HIGH 0.895f /* of standing upright */
#define HIPS_RADPS 13.0f
#define BODIES_APART_M 0.56f
#define SETS_OUT_FROM 0.10f
#define FOOT_GOES_FROM 0.50f /* of the wind-up: it comes down with the blow */
#define STEP_IN_MOST_M 0.42f
#define RUNS_FROM_MPS 1.6f
#define RUN_IN_M 0.35f
#define RUN_IN_S 0.22f
#define STEP_IN_MPS 1.2f
#define FRONT_FOOT_M 0.27f
#define POSTURE_PER_S 5.0f
#define FREE_FROM 0.6f  /* of the recovery */
#define LIMB_GIVES 0.8f /* of how deep the blade is, in each part of a step */
#define LIMB_MOST_M 0.008f
#define EASES_S 0.15f
#define STEPS_OFF_M 0.13f
#define STEPS_OFF_S 0.18f
#define BENDS_S 0.20f   /* the body goes first, the hand comes with it */
#define REACHES_S 0.42f /* for a sword that sticks in the ground */
#define DRAWS_S 0.24f
#define BENDS_MOST_M 0.30f
#define TAKES_BELOW_MPS 0.35f
#define TAKES_FROM_M 0.46f
#define DRAWS_AWAY_M 0.12f
#define TO_GUARD_S 0.55f
#define TREMBLES_S 1.2f
#define LEFT_HAND_PER_S 2.2f
#define DRAWS_MPS 0.8f /* a pinched blade, out along itself */
#define YIELDS_FROM_M 0.0015f
#define DEEP_M 0.0035f /* a part of a step that ends deeper is not taken */
#define HIT_LEAST_NS 0.9f
#define HIT_BODY 5.0f /* a hit moves a body more than its impulse: he gives way */
#define HIT_COSTS 0.075f
#define REELS_S 0.42f
#define THROWN_OFF_NS 1.0f
#define THROWN_OFF_S 0.40f

typedef struct { /* what a part of a step goes back to */
    Vec3 hips, hips_mps;
    float face_rad, chest_rad;
    Vec2 lean;
    FighterSword sword;
    FighterFoot foot[SIDE_COUNT];
    MovePose wants;
} Before;

static void phases(Fight *fight, int32_t which, float dt_s);
static void goes_back(Fighter *f, const Before *b);
static void enter(Fighter *f, FighterPhase phase, float long_s);
static void body_moves(Fight *fight, int32_t which, const Terrain *terrain, float dt_s);
static float legs_let_m(const Fighter *f, bool looks_ahead);
static void dash(Fighter *f, const Terrain *terrain, float dt_s);
static void rises_beside(Fighter *f, const Fight *fight);
static void bodies_apart(Fight *fight);
static void pose_body(Fighter *f);
static KatanaPose in_world(const Fighter *f, const MovePose *pose);
static MovePose in_his_frame(const Fighter *f, const KatanaPose *pose);
static KatanaPose where_hands_go(const Fight *fight, int32_t which);
static KatanaPose parry_pose(const Fight *fight, int32_t which);
static void hands_pull(Fighter *f, const KatanaPose *wants, float dt_s);
static void sword_elsewhere(Fight *fight, int32_t which, float dt_s);
static void hands_hold(Fighter *f, float dt_s);
static void sword_drops(Fighter *f, float dt_s);
static SteelFighter steel_of(const Fighter *f, const Vec3 was[JOINT_COUNT], const Terrain *terrain,
                             float dt_s);
static void take_push(Fighter *f, const SteelFighter *steel);
static void give_way(Fight *fight, const SteelFighter steel[], const Terrain *terrain);
static void limbs_give_way(Fighter *f, const BladeShape *blade, const BodyShape *body, bool is_own);
static void hits_tell(Fight *fight, const FightEvent *event);
static void falls(Fighter *f, const Terrain *terrain, float dt_s);
static void rises(Fighter *f, const Terrain *terrain, float dt_s);

static float angle_to(float from_rad, float to_rad) {
    return remainderf(to_rad - from_rad, TAU_F);
}

static Vec3 no_more_than(Vec3 v, float most) {
    const float is = vec3_len(v);
    return is > most ? vec3_scale(v, most / is) : v;
}

static float pace_of(const Fighter *f) { /* of his time against hers */
    return f->make.legend ? 1 : 1 - clampf(f->wish.slow, 0, 0.98f);
}

static float size_of(const Fighter *f) { /* his arms against hers */
    const BodyBuild *b = &f->make.build;
    return (b->upper_arm_m + b->forearm_m + 0.5f * b->hand_m) / HER_ARM_M;
}

static float arm_of(const Fighter *f) { /* from the shoulder to the middle of a fist */
    const BodyBuild *b = &f->make.build;
    return ARM_MOST * (b->upper_arm_m + b->forearm_m + 0.5f * b->hand_m);
}

static float kg_of(const Fighter *f) {
    return f->make.sword_kg + HANDS_KG;
}

static float turn_kgm2_of(const Fighter *f) { /* about the guard: the sword as a rod, the hands */
    const float all_m = f->make.blade_m + f->make.hilt_m, middle_m = 0.5f * all_m - f->make.hilt_m;
    return f->make.sword_kg * (all_m * all_m / 12 + 0.6f * middle_m * middle_m) +
           HANDS_KG * HANDS_BACK_M * HANDS_BACK_M;
}

void fight_begin(Fight *fight, uint32_t seed) {
    memset(fight, 0, sizeof *fight);
    fight->seed = seed;
}

int32_t fight_add(Fight *fight, const FighterMake *make, const Terrain *terrain, Vec2 at,
                  float face_rad) {
    if (fight->count == FIGHTERS_MAX) {
        return -1;
    }
    Fighter *f = &fight->all[fight->count];
    memset(f, 0, sizeof *f);
    f->make = *make;
    f->wish.at = -1;
    f->wish.face_rad = f->face_rad = face_rad;
    f->poise = 1;
    f->parried_steps = -1;
    f->hips =
        (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) + HIPS_HIGH * make->build.hip_m };
    fight_feet_begin(f->foot, &make->build, terrain, at, face_rad);
    fight_look_begin(&f->look, face_rad);
    f->grip[SIDE_LEFT] = f->grip[SIDE_RIGHT] = 1;
    f->from = f->wants = f->rests = move_posture(POSTURE_MIDDLE);
    f->chest_rad = f->wants.chest_rad;
    pose_body(f);
    f->sword.pose = in_world(f, &f->wants);
    f->wants_was = f->sword.prev = f->sword.pose;
    pose_body(f);
    skeleton_begin_step(&f->body);
    return fight->count++;
}

void fight_throw(Fight *fight, int32_t who, Vec3 mps, Vec3 radps) {
    Fighter *f = &fight->all[who];
    f->phase = PHASE_FALLS;
    f->phase_s = 0;
    f->pressed = false;
    fall_throw(&f->fall, &f->body, mps, radps, &f->make.build, fight->seed * 7u + (uint32_t)who);
    f->sword.vel_mps = vec3_add(f->sword.vel_mps, vec3_scale(mps, 0.8f));
}

static void put_sword(Fighter *f, SwordWhere where) {
    f->sword.where = where;
    f->sword.since_s = 0;
    f->sword.vel_mps = f->sword.spin_radps = (Vec3){ 0, 0, 0 };
}

void fight_disarm(Fight *fight, int32_t who, Vec3 sticks_at, float flight_s) {
    Fighter *f = &fight->all[who];
    const int32_t turns = flight_s > 0.8f ? 2 : 1;
    sword_flight_begin(&f->sword.flight, &f->sword.pose, f->make.blade_m, sticks_at, flight_s,
                       turns);
    put_sword(f, SWORD_FLIES);
    f->grip[SIDE_LEFT] = f->grip[SIDE_RIGHT] = 0;
    f->move = MOVE_NONE;
    f->pressed = false;
    if (f->phase != PHASE_FALLS && f->phase != PHASE_REELS) {
        f->phase = PHASE_GUARD;
    }
}

bool fight_take(Fight *fight, int32_t who) {
    Fighter *f = &fight->all[who];
    const Vec3 hilt =
        vec3_sub(f->sword.pose.guard, vec3_scale(f->sword.pose.axes.fwd, STANCE_RIGHT_GRIP_M));
    const float lacks_m =
        vec3_len(vec3_sub(hilt, f->body.joint[JOINT_SHOULDER + SIDE_RIGHT])) - arm_of(f);
    const bool stands = hypotf(f->hips_mps.x, f->hips_mps.y) < TAKES_BELOW_MPS;
    if (f->sword.where != SWORD_LIES || f->phase != PHASE_GUARD || !stands ||
        lacks_m > BENDS_MOST_M) {
        return false;
    }
    f->bends_m = clampf(lacks_m + 0.08f, 0.10f, BENDS_MOST_M);
    f->flight_ends = f->sword.pose;
    put_sword(f, SWORD_TAKEN);
    return true;
}

/* The sword where no hand moves it, and the hand that comes for it. */
static void sword_elsewhere(Fight *fight, int32_t which, float dt_s) {
    Fighter *f = &fight->all[which];
    FighterSword *sword = &f->sword;
    const float was_s = sword->since_s, flies_s = sword->flight.flight_s;
    sword->since_s += dt_s;
    if (sword->where == SWORD_FLIES) {
        sword->pose = sword_flight_pose(&sword->flight, sword->since_s);
        if (was_s < flies_s && sword->since_s >= flies_s) {
            const float in_m = f->make.blade_m - SWORD_STICKS_M;
            const FightEvent event = {
                .with = MEETS_GROUND,
                .who = which,
                .whom = which,
                .at = vec3_add(sword->pose.guard, vec3_scale(sword->pose.axes.fwd, in_m)),
                .normal = { 0, 0, 1 },
                .impulse_ns = f->make.sword_kg * sword_flight_hits_mps(&sword->flight),
                .along = { in_m, 0 }
            };
            hits_tell(fight, &event);
        }
        if (sword->since_s > flies_s + TREMBLES_S) {
            put_sword(f, SWORD_LIES);
        }
    } else if (sword->where == SWORD_TAKEN) {
        f->grip[SIDE_RIGHT] = shape_smooth(0.25f * BENDS_S, REACHES_S, sword->since_s);
        const float share = shape_smooth(REACHES_S, REACHES_S + DRAWS_S, sword->since_s);
        const Vec3 at = f->flight_ends.guard, fwd = f->flight_ends.axes.fwd;
        const Vec2 off = vec2_norm((Vec2){ at.x - f->hips.x, at.y - f->hips.y });
        const Vec3 away = { DRAWS_AWAY_M * share * off.x, DRAWS_AWAY_M * share * off.y, 0 };
        /* up along itself, and away from his legs */
        sword->pose.guard =
            vec3_add(vec3_sub(at, vec3_scale(fwd, (SWORD_STICKS_M + 0.04f) * share)), away);
        const Vec3 fist = vec3_sub(sword->pose.guard, vec3_scale(fwd, STANCE_RIGHT_GRIP_M));
        const Vec3 arm = vec3_sub(fist, f->body.joint[JOINT_SHOULDER + SIDE_RIGHT]);
        const float far_m = vec3_len(arm), over_m = fmaxf(far_m - 0.97f * arm_of(f), 0);
        sword->pose.guard =
            vec3_sub(sword->pose.guard, vec3_scale(arm, share * over_m / fmaxf(far_m, 1e-3f)));
        if (sword->since_s > REACHES_S + DRAWS_S) {
            put_sword(f, SWORD_IN_HANDS);
            f->wants_was = sword->pose;
            enter(f, PHASE_RECOVER, TO_GUARD_S);
        }
    }
}

void fight_push(Fight *fight, int32_t who, Vec2 mps) {
    Fighter *f = &fight->all[who];
    if (f->phase == PHASE_FALLS || f->make.legend) {
        return;
    }
    f->pressed = false;
    f->hips_mps.x += mps.x;
    f->hips_mps.y += mps.y;
    f->lean_ps = vec2_add(f->lean_ps, vec2_scale(mps, 0.8f));
    enter(f, PHASE_REELS, REELS_S);
}

void fight_rise(Fight *fight, int32_t who, const Terrain *terrain, float lasts_s) {
    Fighter *f = &fight->all[who];
    if (f->phase != PHASE_FALLS || f->rises) {
        return;
    }
    const Vec3 lies = f->body.joint[JOINT_PELVIS];
    const Vec3 hilt =
        vec3_sub(f->sword.pose.guard, vec3_scale(f->sword.pose.axes.fwd, HANDS_BACK_M));
    const bool has = f->sword.where == SWORD_IN_HANDS;
    rise_begin(&f->rise, &f->body, &f->make.build, terrain_height(terrain, lies.x, lies.y),
               has ? &hilt : NULL, lasts_s);
    if (has && !f->rise.takes_hilt) { /* out of his reach: it stays where it lies */
        put_sword(f, SWORD_LIES);
        f->grip[SIDE_LEFT] = f->grip[SIDE_RIGHT] = 0;
    }
    f->rises = true;
    f->risen_with = f->risen_share = 0;
    f->poise = 1;
    f->fell = false;
}

/* The pose he will stand in, over the foot he sets first; the sword comes up with his hand. */
static void rises(Fighter *f, const Terrain *terrain, float dt_s) {
    const Vec2 at = rise_place(&f->rise);
    Skeleton stands = f->body, body = f->body;
    f->hips =
        (Vec3){ at.x, at.y, terrain_height(terrain, at.x, at.y) + HIPS_HIGH * f->make.build.hip_m };
    f->hips_mps = (Vec3){ 0, 0, 0 };
    f->lean = f->lean_ps = (Vec2){ 0, 0 };
    f->wants = f->rests = move_posture(f->wish.posture);
    f->chest_rad = f->wants.chest_rad;
    f->chest_radps = f->face_radps = 0;
    fight_feet_begin(f->foot, &f->make.build, terrain, at, f->face_rad);
    const Vec3 lies = f->body.joint[JOINT_PELVIS];
    const KatanaPose has = f->sword.pose;
    pose_body(f);
    f->sword.pose = in_world(f, &f->wants); /* where the hands will be: for that pose alone */
    pose_body(f);
    stands = f->body;
    const KatanaPose there = f->sword.pose;
    f->sword.pose = has;
    f->body = body;
    f->hips = lies;
    const bool goes_on = rise_step(&f->rise, &stands, &f->body, dt_s);
    if (rise_has_hilt(&f->rise)) { /* it goes with his right hand, and turns as he gets up */
        const Vec3 palm = vec3_lerp(f->body.joint[JOINT_WRIST + SIDE_RIGHT],
                                    f->body.joint[JOINT_HAND + SIDE_RIGHT], 0.5f);
        f->risen_with = goes_on ? f->risen_with + dt_s : 1;
        const float takes = fminf(f->risen_with / 0.25f, 1);
        KatanaPose goes = has;
        /* of the turn that is left so much as of the way up that is left: both end together */
        const float share = rise_share(&f->rise), left = 1 - f->risen_share;
        const float turns = left > 1e-4f ? clampf((share - f->risen_share) / left, 0, 1) : 1;
        f->risen_share = share;
        goes.axes = body_axes_from(vec3_lerp(has.axes.left, there.axes.left, turns),
                                   vec3_lerp(has.axes.up, there.axes.up, turns));
        const Vec3 held = vec3_add(palm, vec3_scale(goes.axes.fwd, STANCE_RIGHT_GRIP_M));
        goes.guard = vec3_lerp(has.guard, held, takes);
        f->sword.pose = goes;
    }
    if (!goes_on) {
        f->rises = false;
        f->hips = (Vec3){ at.x, at.y, f->body.joint[JOINT_PELVIS].z };
        f->phase = PHASE_RECOVER; /* the sword goes on into his guard */
        f->move = MOVE_NONE;
        f->from = in_his_frame(f, &f->sword.pose);
        f->from.hips_rad = f->wants.hips_rad;
        f->from.chest_rad = f->wants.chest_rad;
        f->phase_s = 0;
        f->phase_long_s = 0.5f;
        f->wants_was = f->sword.pose;
        if (f->sword.where != SWORD_IN_HANDS) {
            f->phase = PHASE_GUARD;
        }
    }
}

bool fighter_is_free(const Fighter *f) {
    return f->sword.where == SWORD_IN_HANDS &&
           (f->phase == PHASE_GUARD ||
            (f->phase == PHASE_RECOVER && f->phase_s >= FREE_FROM * f->phase_long_s));
}

float fighter_reach_m(const Fighter *f) {
    return size_of(f) * 0.60f + 0.80f * f->make.blade_m;
}

/* ---- a step ---- */

void fight_step(Fight *fight, const FighterWish wish[], const Terrain *terrain, float dt_s) {
    const float part_s = dt_s / FIGHT_PARTS;
    const int32_t count = fight->count;
    bool touched[MEETS_FINGERS + 1][FIGHTERS_MAX][FIGHTERS_MAX];
    memcpy(touched, fight->touches, sizeof touched);
    memset(fight->touches, 0, sizeof fight->touches);
    fight->event_count = 0;
    fight->step++;
    for (int32_t i = 0; i < count; i++) {
        Fighter *f = &fight->all[i];
        f->wish = wish[i];
        f->parts_left = FIGHT_PARTS;
        f->lands_mps = 0;
        skeleton_begin_step(&f->body);
        f->sword.prev = f->sword.pose;
        if (f->parried_steps >= 0) {
            f->parried_steps++;
        }
    }
    for (int32_t part = 0; part < FIGHT_PARTS; part++) {
        Before before[FIGHTERS_MAX];
        Vec3 was[FIGHTERS_MAX][JOINT_COUNT];
        SteelFighter steel_was[FIGHTERS_MAX], steel[FIGHTERS_MAX];
        for (int32_t i = 0; i < count; i++) {
            Fighter *f = &fight->all[i];
            before[i] = (Before){ .hips = f->hips,
                                  .hips_mps = f->hips_mps,
                                  .face_rad = f->face_rad,
                                  .chest_rad = f->chest_rad,
                                  .lean = f->lean,
                                  .sword = f->sword,
                                  .wants = f->wants };
            memcpy(before[i].foot, f->foot, sizeof f->foot);
            memcpy(was[i], f->body.joint, sizeof was[i]);
            steel_was[i] = steel_of(f, NULL, terrain, part_s);
        }
        for (int32_t i = 0; i < count; i++) {
            const float his_s = part_s * pace_of(&fight->all[i]);
            phases(fight, i, his_s);
            body_moves(fight, i, terrain, his_s);
        }
        bodies_apart(fight);
        for (int32_t i = 0; i < count; i++) {
            Fighter *f = &fight->all[i];
            if (f->phase == PHASE_FALLS) {
                if (f->rises) {
                    rises_beside(f, fight);
                }
                falls(f, terrain, part_s * pace_of(f));
            } else {
                pose_body(f);
            }
        }
        for (int32_t i = 0; i < count; i++) {
            Fighter *f = &fight->all[i];
            const float his_s = part_s * pace_of(f);
            if (f->sword.where != SWORD_IN_HANDS) {
                sword_elsewhere(fight, i, his_s);
            } else if (f->phase == PHASE_FALLS) {
                sword_drops(f, his_s);
            } else if (f->make.legend) {
                hands_hold(f, part_s);
            } else {
                const KatanaPose wants = where_hands_go(fight, i);
                hands_pull(f, &wants, his_s);
            }
        }
        for (int32_t i = 0; i < count; i++) {
            steel[i] = steel_of(&fight->all[i], was[i], terrain, part_s);
        }
        FightEvent event[FIGHT_EVENTS_MAX];
        const int32_t events = fight_steel_part(steel, count, event, 0, FIGHT_EVENTS_MAX, part_s);
        int32_t who, whom;
        const float deep_before_m = fight_steel_depth(steel_was, count, &who, &whom);
        for (int32_t i = 0; i < count; i++) {
            fight->all[i].sword.pose = steel[i].pose;
            const float pace = 1 / pace_of(&fight->all[i]);
            fight->all[i].sword.vel_mps = vec3_scale(steel[i].vel_mps, pace);
            fight->all[i].sword.spin_radps = vec3_scale(steel[i].spin_radps, pace);
            take_push(&fight->all[i], &steel[i]);
            if (fight->all[i].phase != PHASE_FALLS) {
                pose_body(&fight->all[i]);
            }
        }
        give_way(fight, steel, terrain);
        bool is_back[FIGHTERS_MAX] = { false };
        const int32_t rounds = 2 * count;
        for (int32_t round = 0; round <= rounds; round++) {
            for (int32_t i = 0; i < count; i++) {
                steel[i] = steel_of(&fight->all[i], NULL, terrain, part_s);
            }
            float deep_m = fight_steel_depth(steel, count, &who, &whom);
            for (int32_t a = 0; a < count; a++) {
                for (int32_t b = a + 1; b < count; b++) {
                    if (fight_steel_jumped(steel_was, steel, a, b)) {
                        deep_m = 1;
                        who = a;
                        whom = b;
                    }
                }
            }
            if (deep_m <= fmaxf(DEEP_M, deep_before_m) || round == rounds) {
                break;
            }
            /* Not taken: whoever closes on a blade is where he was, at rest against it; if that is
             * not enough, whose blade it is too. So a blade can always leave. */
            fight->held_back++;
            const int32_t back = is_back[whom] ? who : whom;
            is_back[back] = true;
            goes_back(&fight->all[back], &before[back]);
            if (back == who && !fight->all[who].make.legend) { /* out along itself it always can */
                Fighter *f = &fight->all[who];
                const Vec3 draws = vec3_scale(f->sword.pose.axes.fwd, -DRAWS_MPS * part_s);
                f->sword.pose.guard = vec3_add(f->sword.pose.guard, draws);
                before[who].sword.pose = f->sword.pose;
            }
        }
        for (int32_t i = 0; i < events; i++) {
            hits_tell(fight, &event[i]);
        }
    }
    for (int32_t i = 0; i < fight->event_count; i++) {
        FightEvent *event = &fight->event[i];
        event->is_new = !touched[event->with][event->who][event->whom];
        fight->touches[event->with][event->who][event->whom] = true;
    }
}

static void goes_back(Fighter *f, const Before *b) {
    f->hips = b->hips;
    f->face_rad = b->face_rad;
    f->chest_rad = b->chest_rad;
    f->lean = b->lean;
    f->wants = b->wants; /* feet and hips too, or his legs close on the blade */
    f->eases_s = EASES_S;
    if (f->steps_off_s <= 0) {
        memcpy(f->foot, b->foot, sizeof f->foot);
    }
    f->sword.pose = b->sword.pose;
    f->hips_mps = vec3_scale(b->hips_mps, 0.5f);
    f->face_radps = f->chest_radps = 0;
    f->lean_ps = (Vec2){ 0, 0 };
    f->sword.vel_mps = f->sword.spin_radps = (Vec3){ 0, 0, 0 };
    if (f->phase != PHASE_FALLS) {
        pose_body(f);
    }
}

/* ---- what he is about ---- */

static void enter(Fighter *f, FighterPhase phase, float long_s) {
    f->from = phase == PHASE_WIND_UP ? f->wants : in_his_frame(f, &f->sword.pose);
    if (phase != PHASE_WIND_UP) {
        f->from.hips_rad = f->wants.hips_rad;
        f->from.chest_rad = f->wants.chest_rad;
        f->from.ahead = f->wants.ahead;
        f->from.down_m = f->wants.down_m;
    }
    f->phase = phase;
    f->phase_s = 0;
    f->phase_long_s = long_s;
}

static void phases(Fight *fight, int32_t which, float dt_s) {
    Fighter *f = &fight->all[which];
    const FighterWish *wish = &f->wish;
    if (f->phase == PHASE_FALLS) {
        f->phase_s += dt_s;
        return;
    }
    if (f->poise <= 0 || (f->loses_feet && f->phase == PHASE_REELS)) {
        f->phase = PHASE_FALLS;
        f->phase_s = 0;
        f->fell = true;
        fall_begin(&f->fall, &f->body, f->hips_mps, &f->make.build,
                   fight->seed * 7u + (uint32_t)which);
        return;
    }
    if (f->pressed && (f->phase == PHASE_CUT || f->phase == PHASE_THROUGH)) {
        return; /* he pushes on, and gets nowhere */
    }
    f->pressed = false;
    const bool in_move = f->phase == PHASE_WIND_UP || f->phase == PHASE_CUT;
    f->phase_s += dt_s * (in_move ? f->make.quick * (0.85f + 0.3f * wish->hurry) : 1);
    if (wish->holds && (f->phase == PHASE_WIND_UP || f->phase == PHASE_CUT)) {
        f->phase_s = fminf(f->phase_s, 0.999f * f->phase_long_s);
    }
    if (f->phase == PHASE_WIND_UP && wish->breaks_off) {
        enter(f, PHASE_RECOVER, 0.5f * move_phase_s(f->move, PHASE_RECOVER));
    }
    if (fighter_is_free(f) && wish->move != MOVE_NONE) {
        f->move = wish->move;
        f->has_hit = false;
        enter(f, PHASE_WIND_UP, move_phase_s(f->move, PHASE_WIND_UP));
        return;
    }
    if (f->phase == PHASE_GUARD || f->phase_s < f->phase_long_s) {
        return;
    }
    switch (f->phase) {
    case PHASE_WIND_UP:
    case PHASE_CUT: { /* the wish goes on in one swing: `from` is not needed on the way */
        const FighterPhase next = f->phase == PHASE_WIND_UP ? PHASE_CUT : PHASE_THROUGH;
        f->phase = next;
        f->phase_s = 0;
        f->phase_long_s = move_phase_s(f->move, next);
        break;
    }
    case PHASE_THROUGH: enter(f, PHASE_RECOVER, move_phase_s(f->move, PHASE_RECOVER)); break;
    default:
        f->phase = PHASE_GUARD;
        f->phase_s = f->phase_long_s = 0;
        f->move = MOVE_NONE;
        break;
    }
}

/* ---- the body, from the ground up ---- */

/* who runs leans into it, and more while he gets faster */
static float run_leans(const Fighter *f) {
    const Vec2 is = { f->hips_mps.x, f->hips_mps.y }, wants = f->wish.go_mps;
    const float ahead = is.x * cosf(f->face_rad) + is.y * sinf(f->face_rad);
    const float lacks = clampf(vec2_len(wants) - ahead, 0, 2);
    return vec2_len(wants) < RUNS_FROM_MPS ? 0 : 0.04f * clampf(ahead, 0, 4) + 0.09f * lacks;
}

static float spring(float off, float speed, float radps, float damped) {
    return radps * radps * off - 2 * damped * radps * speed;
}

/* as he wishes; in fear, if he wishes nothing, half a step back */
static Vec2 goes_where(const Fighter *f) {
    if (f->sword.where == SWORD_TAKEN) { /* an arm's length from it, or he draws it into his leg */
        const Vec2 to = { f->flight_ends.guard.x - f->hips.x, f->flight_ends.guard.y - f->hips.y };
        const float far_m = fmaxf(vec2_len(to), 1e-3f);
        return vec2_scale(to, clampf(4 * (far_m - TAKES_FROM_M), -0.6f, 0.3f) / far_m);
    }
    if (f->look.fear <= 0 || vec2_len(f->wish.go_mps) > 0) {
        return f->wish.go_mps;
    }
    const Vec2 off = vec2_sub(f->look.back_to, (Vec2){ f->hips.x, f->hips.y });
    const float far_m = vec2_len(off);
    return far_m < 0.08f ? (Vec2){ 0, 0 } : vec2_scale(off, clampf(3 * far_m, 0, 0.8f) / far_m);
}

static void body_moves(Fight *fight, int32_t which, const Terrain *terrain, float dt_s) {
    Fighter *f = &fight->all[which];
    if (f->phase == PHASE_FALLS) {
        return;
    }
    if (f->wish.dashes) {
        dash(f, terrain, dt_s);
        return;
    }
    const FighterWish *wish = &f->wish;
    const bool reels = f->phase == PHASE_REELS;
    const float share = f->phase_long_s > 0 ? f->phase_s / f->phase_long_s : 0;
    const MovePose calm = move_posture(wish->posture),
                   posture = fight_look_posture(&f->look, &calm);
    const MovePose wanted = f->wants;
    f->rests = move_between(&f->rests, &posture, fminf(POSTURE_PER_S * dt_s, 1));
    if (wish->poses) {
        /* hers goes on from where it is (below) */
    } else if (reels) {
        const MovePose slack = move_posture(POSTURE_LOW);
        f->wants = move_between(&f->from, &slack, clampf(2 * share, 0, 1));
    } else {
        f->wants = move_pose(f->move, f->phase, share, &f->from, &f->rests);
    }
    if (f->sword.where == SWORD_TAKEN) { /* he bends to it, and comes up with it */
        const float t = f->sword.since_s;
        const float bends =
            shape_smooth(0, BENDS_S, t) - 0.6f * shape_smooth(REACHES_S, REACHES_S + DRAWS_S, t);
        f->wants.ahead += 1.4f * f->bends_m * bends;
        f->wants.down_m += 0.6f * f->bends_m * bends;
    }
    if (f->eases_s > 0) { /* he was held: no leap to where he would be by now */
        f->wants = move_between(&wanted, &f->wants, fminf(dt_s / f->eases_s, 1));
        f->eases_s -= dt_s;
    }
    if (wish->poses) { /* within the step evenly from the last pose to this one */
        f->wants = move_between(&f->wants, &wish->pose, 1 / (float)f->parts_left);
        f->parts_left = f->parts_left > 1 ? f->parts_left - 1 : 1;
    }
    float to_face = wish->face_rad;
    Vec2 way = { cosf(f->face_rad), sinf(f->face_rad) };
    const float reach_m = fighter_reach_m(f);
    float far_m = reach_m;
    if (wish->aims || (wish->at >= 0 && wish->at < fight->count)) {
        const Vec3 there =
            wish->aims ? (Vec3){ wish->aim.x, wish->aim.y, 0 } : fight->all[wish->at].hips;
        const Vec3 off = vec3_sub(there, f->hips);
        way = vec2_norm((Vec2){ off.x, off.y });
        far_m = hypotf(off.x, off.y);
        to_face = atan2f(off.y, off.x);
    }
    const bool strikes = f->move != MOVE_NONE && f->move != MOVE_PARRY;
    /* one who comes running goes over into the cut with a long last stride */
    const float runs_mps = f->hips_mps.x * way.x + f->hips_mps.y * way.y;
    const bool runs = runs_mps > RUNS_FROM_MPS;
    const float front_m = FRONT_FOOT_M * size_of(f), needs_m = far_m - reach_m + front_m;
    const float runs_in_m = RUN_IN_M + RUN_IN_S * runs_mps; /* so far off the foot can come down */
    const bool may_wait = wish->holds && f->phase == PHASE_WIND_UP; /* he steps when he cuts */
    if (may_wait ||
        (f->phase != PHASE_WIND_UP && f->phase != PHASE_CUT && f->phase != PHASE_THROUGH)) {
        f->foot_goes = false;
    } else if (strikes && !f->foot_goes &&
               (runs ? needs_m < runs_in_m : f->phase == PHASE_CUT || share > FOOT_GOES_FROM)) {
        /* from now on that place holds: the front foot carries the cut there */
        const float goes_m = clampf(needs_m, front_m, runs ? runs_in_m : front_m + STEP_IN_MOST_M);
        f->foot_goes = true;
        f->cut_to = vec2_add((Vec2){ f->hips.x, f->hips.y }, vec2_scale(way, goes_m));
    }
    /* the weight sets out before the foot */
    const bool sets_out =
        strikes && !runs && !may_wait && f->phase == PHASE_WIND_UP && share > SETS_OUT_FROM;
    const Vec2 goes_mps = reels ? (Vec2){ 0, 0 }
                          : sets_out
                              ? vec2_scale(way, clampf((far_m - reach_m) * 5, 0, STEP_IN_MPS))
                              : goes_where(f);
    const FeetWish feet = {
        f->hips,   { f->hips_mps.x, f->hips_mps.y }, goes_mps, f->face_rad, strikes && f->foot_goes,
        f->cut_to, reels ? 1 : wish->hurry
    };
    if (f->pressed) { /* his arms are folded against what stands: all of him stands there */
        const float goes = f->hips_mps.x * way.x + f->hips_mps.y * way.y;
        const float stays = fmaxf(goes, 0) * fminf(PRESSED_PER_S * dt_s, 1);
        f->hips_mps.x -= way.x * stays;
        f->hips_mps.y -= way.y * stays;
    }
    /* the hips are a weight that only the feet can push, and what hits him */
    const Vec2 press = fight_feet_press_for(f->foot, &feet, &f->make.build);
    const Vec2 push = fight_feet_push(f->hips, press, &f->make.build);
    f->hips_mps.x += push.x * dt_s;
    f->hips_mps.y += push.y * dt_s;
    f->loses_feet = fight_feet_are_lost(f->foot, &feet, &f->make.build);
    fight_feet_step(f->foot, &feet, &f->make.build, terrain, dt_s);
    const Vec2 to = { f->hips.x + f->hips_mps.x * dt_s, f->hips.y + f->hips_mps.y * dt_s };
    const Vec2 held = fight_feet_hold(f->foot, to, f->hips.z, f->face_rad, &f->make.build);
    if (held.x != to.x || held.y != to.y) { /* a leg at its end stops him, it does not pull */
        const Vec2 out = vec2_norm(vec2_sub(to, held));
        const float goes = fmaxf(f->hips_mps.x * out.x + f->hips_mps.y * out.y, 0);
        f->hips_mps.x -= goes * out.x;
        f->hips_mps.y -= goes * out.y;
    }
    const float held_m = vec2_len(vec2_sub(held, to)), most_step_m = 3 * dt_s;
    const Vec2 is_at = vec2_lerp(to, held, fminf(1, most_step_m / fmaxf(held_m, 1e-9f)));
    f->hips.x = is_at.x;
    f->hips.y = is_at.y;
    const float ground_m = 0.5f * (f->foot[0].to.z + f->foot[1].to.z);
    const float high_m =
        fminf(ground_m + HIPS_HIGH * f->make.build.hip_m - f->wants.down_m, legs_let_m(f, true));
    const float run_was_m = f->run.up_m;
    fight_run_step(&f->run, f->foot, hypotf(f->hips_mps.x, f->hips_mps.y),
                   f->make.strength * HER_SWORD_KG / f->make.sword_kg, dt_s);
    f->hips.z -= run_was_m; /* the springs know nothing of it */
    f->hips_mps.z += spring(high_m - f->hips.z, f->hips_mps.z, HIPS_RADPS, 1) * dt_s;
    f->hips.z += f->hips_mps.z * dt_s + f->run.up_m;
    const float most_m = legs_let_m(f, false);
    if (f->hips.z > most_m) {
        f->hips.z = most_m;
        f->hips_mps.z = fminf(f->hips_mps.z, 0);
    }
    /* he turns, the trunk after the hips */
    fight_look_step(fight, which, to_face, dt_s);
    f->steps_off_s = fmaxf(f->steps_off_s - dt_s, 0);
    const float turn = angle_to(f->face_rad, f->look.faces_rad);
    f->face_radps += spring(clampf(turn, -0.7f, 0.7f), f->face_radps, FACE_RADPS, 1) * dt_s;
    f->face_radps = clampf(f->face_radps, -FACE_MOST_RADPS, FACE_MOST_RADPS);
    f->face_rad = remainderf(f->face_rad + f->face_radps * dt_s, TAU_F);
    const float looks = (f->phase == PHASE_GUARD ? f->look.chest_rad : 0) + f->run.chest_rad;
    f->chest_radps +=
        spring(f->wants.chest_rad + looks - f->chest_rad, f->chest_radps, CHEST_RADPS, 0.8f) * dt_s;
    f->chest_rad += f->chest_radps * dt_s;
    if (fabsf(f->chest_rad) > CHEST_MOST_RAD) {
        f->chest_rad = clampf(f->chest_rad, -CHEST_MOST_RAD, CHEST_MOST_RAD);
        f->chest_radps = 0;
    }
    /* he leans into what speeds him up */
    const Vec2 ahead = { cosf(f->face_rad), sinf(f->face_rad) };
    const Vec2 leans = vec2_add(vec2_scale(ahead, f->wants.ahead + run_leans(f)),
                                vec2_scale(push, 0.15f / GRAVITY_MPS2));
    f->lean_ps.x += spring(leans.x - f->lean.x, f->lean_ps.x, LEAN_RADPS, 0.8f) * dt_s;
    f->lean_ps.y += spring(leans.y - f->lean.y, f->lean_ps.y, LEAN_RADPS, 0.8f) * dt_s;
    f->lean = vec2_add(f->lean, vec2_scale(f->lean_ps, dt_s));
    const float leaning = vec2_len(f->lean);
    if (leaning > LEAN_MOST) {
        f->lean = vec2_scale(f->lean, LEAN_MOST / leaning);
        f->lean_ps = (Vec2){ 0, 0 };
    }
}

/* so high the hips can be over the feet: the farther apart these are, the lower. looks_ahead: a
 * foot in the air counts where it will stand, so he sinks into a long step before he lands */
static float legs_let_m(const Fighter *f, bool looks_ahead) {
    const BodyBuild *b = &f->make.build;
    float least_m = 1e9f;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const FighterFoot *foot = &f->foot[side];
        if (!looks_ahead && !fight_foot_stands(foot)) {
            continue;
        }
        const float hips_rad = f->face_rad + f->wants.hips_rad, on_s = fmaxf(foot->left_s, 0);
        const Vec2 out = vec2_rot((Vec2){ 0, side_sign(side) * b->half_hips_m }, hips_rad);
        const Vec2 off = { foot->to.x - f->hips.x - out.x - f->hips_mps.x * on_s,
                           foot->to.y - f->hips.y - out.y - f->hips_mps.y * on_s };
        const Vec2 fwd = { cosf(foot->to_rad), sinf(foot->to_rad) };
        least_m = fminf(least_m, foot->to.z + fight_foot_lets_m(off, fwd, b));
    }
    return least_m;
}

/* She is there before an eye has followed; the feet come down under her. */
static void dash(Fighter *f, const Terrain *terrain, float dt_s) {
    const float share = 1 / (float)f->parts_left;
    f->parts_left = f->parts_left > 1 ? f->parts_left - 1 : 1;
    const Vec2 at = { f->hips.x, f->hips.y }, to = vec2_lerp(at, f->wish.dash_to, share);
    f->hips =
        (Vec3){ to.x, to.y, terrain_height(terrain, to.x, to.y) + HIPS_HIGH * f->make.build.hip_m };
    f->hips_mps = (Vec3){ 0, 0, 0 };
    f->face_radps = 0;
    f->face_rad += share * angle_to(f->face_rad, f->wish.face_rad);
    f->wants = f->wish.poses ? move_between(&f->wants, &f->wish.pose, share) : f->wants;
    f->chest_rad = f->wants.chest_rad;
    f->chest_radps = 0;
    f->lean = f->lean_ps = (Vec2){ 0, 0 };
    fight_feet_begin(f->foot, &f->make.build, terrain, to, f->face_rad);
    (void)dt_s;
}

/* He gets up beside whoever stands there, not into him. */
static void rises_beside(Fighter *f, const Fight *fight) {
    for (int32_t k = 0; k < fight->count; k++) {
        const Fighter *o = &fight->all[k];
        const Vec2 at = rise_place(&f->rise), way = { at.x - o->hips.x, at.y - o->hips.y };
        const float far_m = vec2_len(way), lacks_m = BODIES_APART_M - far_m;
        if (o != f && o->phase != PHASE_FALLS && lacks_m > 0) {
            f->rise.pelvis.x += 0.02f * lacks_m * way.x / fmaxf(far_m, 1e-4f);
            f->rise.pelvis.y += 0.02f * lacks_m * way.y / fmaxf(far_m, 1e-4f);
        }
    }
}

static void bodies_apart(Fight *fight) {
    for (int32_t a = 0; a < fight->count; a++) {
        for (int32_t b = a + 1; b < fight->count; b++) {
            Fighter *p = &fight->all[a], *q = &fight->all[b];
            const Vec2 way = { p->hips.x - q->hips.x, p->hips.y - q->hips.y };
            const float far_m = vec2_len(way), lacks_m = BODIES_APART_M - far_m;
            if (p->phase == PHASE_FALLS || q->phase == PHASE_FALLS || lacks_m <= 0 ||
                p->wish.dashes || q->wish.dashes) {
                continue;
            }
            const Vec2 n = vec2_scale(way, 1 / fmaxf(far_m, 1e-4f));
            const float nears =
                (p->hips_mps.x - q->hips_mps.x) * n.x + (p->hips_mps.y - q->hips_mps.y) * n.y;
            const float share = p->make.legend ? 0
                                : q->make.legend
                                    ? 1
                                    : q->make.body_kg / (p->make.body_kg + q->make.body_kg);
            const float part = 0.02f * lacks_m; /* softly: a shove, no jump */
            const float stops = nears < 0 ? -nears : 0;
            p->hips.x += n.x * part * share;
            p->hips.y += n.y * part * share;
            q->hips.x -= n.x * part * (1 - share);
            q->hips.y -= n.y * part * (1 - share);
            p->hips_mps.x += n.x * stops * share;
            p->hips_mps.y += n.y * stops * share;
            q->hips_mps.x -= n.x * stops * (1 - share);
            q->hips_mps.y -= n.y * stops * (1 - share);
        }
    }
}

/* a hand that holds nothing hangs at his side, at ease */
static StanceHand hangs(const Fighter *f, int32_t side) {
    const float rad = f->face_rad + f->chest_rad, c = cosf(rad), sn = sinf(rad);
    const float out = 0.24f * side_sign(side);
    const Vec3 at = { 0.05f * c - out * sn, 0.05f * sn + out * c, -0.02f };
    return (StanceHand){
        vec3_add(f->hips, vec3_scale(at, size_of(f))),
        { { 0.25f * c, 0.25f * sn, -0.968f }, { 0.968f * c, 0.968f * sn, 0.25f }, { sn, -c, 0 } }
    };
}

static void pose_body(Fighter *f) {
    Stance *stance = &f->stance;
    stance->hips = f->hips;
    stance->pelvis_rad = f->face_rad + f->wants.hips_rad;
    stance->chest_rad = f->face_rad + f->chest_rad;
    stance->lean = f->lean;
    stance->head_rad = f->face_rad + f->look.head_rad;
    stance->bow = 0.06f;
    const bool one_hand = f->wish.one_hand;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        stance->foot[side] = fight_foot_now(&f->foot[side], side);
        stance->grip[side] = side == SIDE_LEFT && one_hand ? 0 : f->grip[side];
        stance->hand[side] = hangs(f, side);
    }
    stance->sword[SIDE_RIGHT] = f->sword.pose;
    stance->both = !one_hand;
    stance_pose(stance, &f->make.build, &f->body);
}

/* ---- the hands ---- */

static KatanaPose in_world(const Fighter *f, const MovePose *pose) {
    const float size = size_of(f), c = cosf(f->face_rad), s = sinf(f->face_rad);
    const BodyAxes level = { { c, s, 0 }, { -s, c, 0 }, { 0, 0, 1 } };
    const Vec3 fwd = body_axes_vector(&level, pose->fwd),
               edge = body_axes_vector(&level, pose->edge);
    return (KatanaPose){ vec3_add(f->body.joint[JOINT_NECK],
                                  body_axes_vector(&level, vec3_scale(pose->guard, size))),
                         body_axes_from(vec3_cross(edge, fwd), edge) };
}

static MovePose in_his_frame(const Fighter *f, const KatanaPose *pose) {
    const float size = size_of(f), c = cosf(f->face_rad), s = sinf(f->face_rad);
    const Vec3 off = vec3_scale(vec3_sub(pose->guard, f->body.joint[JOINT_NECK]), 1 / size);
    const Vec3 fwd = pose->axes.fwd, edge = pose->axes.up;
    return (MovePose){ .guard = { c * off.x + s * off.y, -s * off.x + c * off.y, off.z },
                       .fwd = { c * fwd.x + s * fwd.y, -s * fwd.x + c * fwd.y, fwd.z },
                       .edge = { c * edge.x + s * edge.y, -s * edge.x + c * edge.y, edge.z } };
}

static KatanaPose where_hands_go(const Fight *fight, int32_t which) {
    const Fighter *f = &fight->all[which];
    if (f->move == MOVE_PARRY && (f->phase == PHASE_WIND_UP || f->phase == PHASE_CUT) &&
        f->wish.at >= 0 && f->wish.at < fight->count) {
        return parry_pose(fight, which);
    }
    KatanaPose there = in_world(f, &f->wants);
    there.guard.z += f->run.carried_m;
    return there;
}

/* His blade meets the other's across it with its strong part, then beats it back. */
static KatanaPose parry_pose(const Fight *fight, int32_t which) {
    const Fighter *f = &fight->all[which], *o = &fight->all[f->wish.at];
    const KatanaPose plain = in_world(f, &f->wants);
    const Vec3 theirs = o->sword.pose.axes.fwd, r = vec3_scale(theirs, 0.65f * o->make.blade_m);
    const Vec3 mps = vec3_add(o->sword.vel_mps, vec3_cross(o->sword.spin_radps, r));
    const float fast = vec3_len(mps);
    if (fast < 2) {
        return plain;
    }
    const float size = size_of(f), c = cosf(f->face_rad), s = sinf(f->face_rad);
    const BodyAxes level = { { c, s, 0 }, { -s, c, 0 }, { 0, 0, 1 } };
    const Vec3 neck = f->body.joint[JOINT_NECK];
    const Vec3 off =
        vec3_sub(vec3_add(vec3_add(o->sword.pose.guard, r), vec3_scale(mps, 0.05f)), neck);
    const Vec3 meets = { clampf(vec3_dot(off, level.fwd), 0.34f * size, 0.62f * size),
                         clampf(vec3_dot(off, level.left), -0.36f * size, 0.36f * size),
                         clampf(off.z, -0.35f * size, 0.36f * size) };
    Vec3 across = vec3_cross(theirs, vec3_scale(mps, 1 / fast));
    across = vec3_scale(across, across.z < 0 ? -1.0f : 1.0f);
    const Vec3 fwd =
        vec3_norm(vec3_add(across, vec3_add(vec3_scale(level.fwd, 0.35f), (Vec3){ 0, 0, 0.55f })));
    const float beats = f->phase == PHASE_CUT ? f->phase_s / f->phase_long_s : 0;
    const Vec3 back = vec3_scale(mps, -1 / fast);
    const Vec3 at = vec3_add(vec3_add(neck, body_axes_vector(&level, meets)),
                             vec3_scale(back, -0.03f + 0.14f * beats));
    const Vec3 left = vec3_cross(back, fwd);
    const KatanaPose there = { vec3_sub(at, vec3_scale(fwd, 0.30f * f->make.blade_m)),
                               vec3_len(left) > 0.05f ? body_axes_from(left, back) : plain.axes };
    if (f->phase == PHASE_CUT) {
        return there;
    }
    /* from where the hands were, not in a jump */
    const KatanaPose was = in_world(f, &f->from);
    const float share = clampf(f->phase_s / f->phase_long_s, 0, 1);
    const float t = share * share * (3 - 2 * share);
    return (KatanaPose){ vec3_lerp(was.guard, there.guard, t),
                         body_axes_from(vec3_lerp(was.axes.left, there.axes.left, t),
                                        vec3_lerp(was.axes.up, there.axes.up, t)) };
}

/* As springs: towards where it should be and how fast that goes, as hard as hands can. */
static void hands_pull(Fighter *f, const KatanaPose *wants, float dt_s) {
    f->grip[SIDE_LEFT] = fminf(f->grip[SIDE_LEFT] + LEFT_HAND_PER_S * dt_s, 1);
    FighterSword *sword = &f->sword;
    const float w = HANDS_RADPS, firm = f->phase == PHASE_REELS ? 0.35f : f->pressed ? 0.6f : 1;
    if (f->pressed) { /* he leans on what stands, he does not beat on it */
        const float stays = 1 - fminf(PRESSED_PER_S * dt_s, 1);
        sword->vel_mps = vec3_scale(sword->vel_mps, stays);
        sword->spin_radps = vec3_scale(sword->spin_radps, stays);
    }
    const Vec3 wants_mps = no_more_than(
        vec3_scale(vec3_sub(wants->guard, f->wants_was.guard), 1 / dt_s), HANDS_MOST_MPS);
    const Vec3 wants_radps =
        no_more_than(vec3_scale(rotation_between(&f->wants_was.axes, &wants->axes), 1 / dt_s), 32);
    f->wants_was = *wants;
    const Vec3 off = vec3_sub(wants->guard, sword->pose.guard),
               turn = rotation_between(&sword->pose.axes, &wants->axes);
    const Vec3 pull = vec3_add(vec3_scale(off, firm * w * w),
                               vec3_scale(vec3_sub(wants_mps, sword->vel_mps), 2 * firm * w));
    const Vec3 twist = vec3_add(vec3_scale(turn, firm * w * w),
                                vec3_scale(vec3_sub(wants_radps, sword->spin_radps), 2 * firm * w));
    const float strong = f->make.strength * firm;
    sword->vel_mps =
        vec3_add(sword->vel_mps, vec3_scale(no_more_than(pull, HANDS_MPS2 * strong), dt_s));
    sword->vel_mps = no_more_than(sword->vel_mps, HANDS_MOST_MPS);
    sword->spin_radps =
        vec3_add(sword->spin_radps, vec3_scale(no_more_than(twist, TURNS_RADPS2 * strong), dt_s));
}

/* Its weight pulls at its middle, ahead of the guard that its place is counted from. */
static void sword_drops(Fighter *f, float dt_s) {
    FighterSword *sword = &f->sword;
    if (f->rises && rise_has_hilt(&f->rise)) {
        sword->vel_mps = sword->spin_radps = (Vec3){ 0, 0, 0 };
        return;
    }
    const Vec3 middle =
        vec3_scale(sword->pose.axes.fwd, 0.5f * f->make.blade_m - 0.5f * f->make.hilt_m);
    const Vec3 pull = { 0, 0, -GRAVITY_MPS2 * dt_s };
    const float turn = kg_of(f) / turn_kgm2_of(f);
    sword->vel_mps = vec3_add(sword->vel_mps, pull);
    sword->spin_radps =
        vec3_add(sword->spin_radps, vec3_scale(vec3_cross(middle, pull), 0.5f * turn));
    if (f->fall.is_thrown) { /* he does not let go of it: one hand, as hard as that can */
        const Vec3 *joint = f->body.joint;
        const int32_t wrist = JOINT_WRIST + SIDE_RIGHT, tips = JOINT_HAND + SIDE_RIGHT;
        const Vec3 palm = vec3_lerp(joint[wrist], joint[tips], 0.5f);
        const Vec3 hilt =
            vec3_sub(sword->pose.guard, vec3_scale(sword->pose.axes.fwd, STANCE_RIGHT_GRIP_M));
        const Vec3 to = vec3_sub(palm, hilt);
        const Vec3 follows = vec3_sub(vec3_scale(to, LOOSE_RADPS), sword->vel_mps);
        sword->vel_mps =
            vec3_add(sword->vel_mps,
                     no_more_than(vec3_scale(follows, LOOSE_RADPS * dt_s), LOOSE_MPS2 * dt_s));
    }
    if (sword->pose.guard.z < f->hips.z + 0.4f && f->phase_s > 0.4f) { /* it comes to rest */
        const float stays = 1 - fminf(2.5f * dt_s, 1);
        sword->vel_mps = vec3_scale(sword->vel_mps, stays);
        sword->spin_radps = vec3_scale(sword->spin_radps, stays);
    }
}

/* Hers go where they go: the speed that takes the sword there within this part of a step. */
static void hands_hold(Fighter *f, float dt_s) {
    FighterSword *sword = &f->sword;
    const KatanaPose wants = in_world(f, &f->wants);
    sword->vel_mps = vec3_scale(vec3_sub(wants.guard, sword->pose.guard), 1 / dt_s);
    sword->spin_radps = vec3_scale(rotation_between(&sword->pose.axes, &wants.axes), 1 / dt_s);
    f->wants_was = wants;
}

static SteelFighter steel_of(const Fighter *f, const Vec3 was[JOINT_COUNT], const Terrain *terrain,
                             float dt_s) {
    const BodyBuild *b = &f->make.build;
    const float arm_m = b->upper_arm_m + b->forearm_m + 0.5f * b->hand_m;
    SteelFighter steel = {
        .pose = f->sword.pose,
        .vel_mps = vec3_scale(f->sword.vel_mps, pace_of(f)),
        .spin_radps = vec3_scale(f->sword.spin_radps, pace_of(f)),
        .kg = kg_of(f),
        .turn_kgm2 = turn_kgm2_of(f),
        .roll_kgm2 = ROLL_KGM2,
        .long_m = f->make.blade_m,
        .is_held = f->phase != PHASE_FALLS && f->sword.where == SWORD_IN_HANDS,
        .is_loose = f->sword.where != SWORD_IN_HANDS,
        .grip_m = { f->grip[SIDE_LEFT] < 1 ? -1 : STANCE_LEFT_GRIP_M, STANCE_RIGHT_GRIP_M },
        .arm_most_m = ARM_MOST * arm_m,
        .arm_least_m = ARM_LEAST * arm_m,
        .body = body_shape(&f->body, was, b, f->make.hat_radius_m, f->make.hat_apex_m, dt_s),
        .ground_m = terrain_height(terrain, f->sword.pose.guard.x, f->sword.pose.guard.y)
    };
    if (f->make.legend) { /* no force moves it, and no arm holds it back */
        steel.kg = steel.turn_kgm2 = steel.roll_kgm2 = LEGEND_KG;
        steel.is_held = false;
        steel.is_hers = true;
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const int32_t joint = JOINT_SHOULDER + side;
        steel.shoulder[side] = f->body.joint[joint];
        if (was) {
            steel.shoulder_mps[side] =
                vec3_scale(vec3_sub(f->body.joint[joint], was[joint]), 1 / dt_s);
        }
    }
    return steel;
}

/* ---- what comes back from the steel ---- */

static void take_push(Fighter *f, const SteelFighter *steel) {
    if (f->phase == PHASE_FALLS || f->make.legend) {
        return;
    }
    const float kg = f->make.body_kg;
    /* arms give: no blow goes through them whole */
    const Vec3 felt = no_more_than(steel->push_ns, ARMS_PASS_ON_N * SIM_DT_S / FIGHT_PARTS);
    const Vec2 push = vec2_scale((Vec2){ felt.x, felt.y }, 1 / kg);
    f->hips_mps.x += push.x;
    f->hips_mps.y += push.y;
    const float over_m = steel->push_height_m - f->hips.z;
    f->lean_ps = vec2_add(f->lean_ps, vec2_scale(push, 3 * clampf(over_m, -0.2f, 0.7f)));
    f->chest_radps += clampf(steel->turn_ns_m / (0.022f * kg), -0.25f, 0.25f);
}

/* A leg that stands does not go with the hips: he sets that foot away from the blade. */
static void steps_off(Fighter *f, int32_t side, Vec2 way, const Terrain *terrain) {
    FighterFoot *foot = &f->foot[side];
    if (fight_foot_stands(foot) && fight_foot_stands(&f->foot[1 - side])) {
        const float x = foot->to.x + STEPS_OFF_M * way.x, y = foot->to.y + STEPS_OFF_M * way.y;
        foot->to = (Vec3){ x, y, terrain_height(terrain, x, y) };
        foot->step_s = foot->left_s = f->steps_off_s = STEPS_OFF_S;
    }
}

/* A body that touches her blade is pushed off it, on its feet. */
static void give_way(Fight *fight, const SteelFighter steel[], const Terrain *terrain) {
    for (int32_t i = 0; i < fight->count; i++) {
        const BladeShape blade = blade_shape(&steel[i].pose, steel[i].long_m);
        for (int32_t k = 0; !steel[i].is_loose && k < fight->count; k++) {
            Fighter *f = &fight->all[k];
            if (f->phase == PHASE_FALLS) {
                limbs_give_way(f, &blade, &steel[k].body, k == i);
            }
            if (k == i || f->phase == PHASE_FALLS || f->make.legend) {
                continue;
            }
            Vec2 out = { 0, 0 };
            int32_t deepest = 0;
            for (int32_t n = 0; n < SOLID_COUNT * BLADE_PIECES; n++) {
                const Rounded *part = &steel[k].body.part[n / BLADE_PIECES];
                if (blade_is_far(&blade, part->a, part->b, part->radius_m)) {
                    continue;
                }
                const BladeGap gap = blade_to_part(&blade, n % BLADE_PIECES, part);
                if (gap.gap_m < 0 && -gap.gap_m > vec2_len(out)) {
                    const Vec2 way = vec2_norm((Vec2){ -gap.normal.x, -gap.normal.y });
                    out = vec2_scale(way, -gap.gap_m);
                    deepest = n / BLADE_PIECES;
                }
            }
            const float lets_m = steel[i].is_hers ? 0 : YIELDS_FROM_M;
            if (vec2_len(out) > lets_m) {
                const Vec2 way = vec2_norm(out);
                const float goes = f->hips_mps.x * way.x + f->hips_mps.y * way.y;
                const float gives = steel[i].is_hers ? 1 : 0.5f;
                if (steel[i].is_hers && deepest >= SOLID_SHANK) {
                    steps_off(f, deepest - SOLID_SHANK, way, terrain);
                }
                f->hips.x += gives * out.x;
                f->hips.y += gives * out.y;
                const float shoves = steel[i].is_hers ? fmaxf(0.4f - goes, 0) : 0;
                f->hips_mps.x += way.x * shoves;
                f->hips_mps.y += way.y * shoves;
                pose_body(f);
            }
        }
    }
}

/* Limp flesh that comes down on a blade goes off it and round it: a limb by itself, so that breast
 * and arm open where a blade is between them. */
static void limbs_give_way(Fighter *f, const BladeShape *blade, const BodyShape *body,
                           bool is_own) {
    Fall *limbs = f->rises ? &f->rise.limbs : &f->fall;
    for (int32_t n = 0; n < SOLID_COUNT * BLADE_PIECES; n++) {
        const int32_t part = n / BLADE_PIECES;
        if (is_own && part >= SOLID_ARM && part < SOLID_THIGH) {
            continue; /* they hold it */
        }
        if (blade_is_far(blade, body->part[part].a, body->part[part].b,
                         body->part[part].radius_m)) {
            continue;
        }
        const BladeGap gap = blade_to_part(blade, n % BLADE_PIECES, &body->part[part]);
        for (int32_t end = 0; gap.gap_m < 0 && end < 2; end++) {
            const int32_t joint = SOLID_ENDS[part][end];
            const Vec3 by = vec3_scale(gap.normal, fmaxf(LIMB_GIVES * gap.gap_m, -LIMB_MOST_M));
            limbs->at[joint] = vec3_add(limbs->at[joint], by);
            limbs->was[joint] = vec3_add(limbs->was[joint], by); /* it is moved, not thrown */
            f->body.joint[joint] = vec3_add(f->body.joint[joint], by);
            f->rise.pelvis.x += f->rises ? by.x : 0; /* he gets up beside it */
            f->rise.pelvis.y += f->rises ? by.y : 0;
        }
    }
}

static void hits_tell(Fight *fight, const FightEvent *event) {
    int32_t same = 0;
    while (same < fight->event_count &&
           !(fight->event[same].with == event->with && fight->event[same].who == event->who &&
             fight->event[same].whom == event->whom)) {
        same++;
    }
    if (same < fight->event_count) {
        const float sum = fight->event[same].impulse_ns + event->impulse_ns;
        if (event->impulse_ns > fight->event[same].impulse_ns) {
            fight->event[same] = *event;
        }
        fight->event[same].impulse_ns = sum;
    } else if (same < FIGHT_EVENTS_MAX) {
        fight->event[fight->event_count++] = *event;
    }
    Fighter *who = &fight->all[event->who], *whom = &fight->all[event->whom];
    if (event->with == MEETS_STEEL && (who->make.legend || whom->make.legend)) {
        Fighter *f = who->make.legend ? whom : who;
        f->pressed = f->phase == PHASE_CUT || f->phase == PHASE_THROUGH;
        return;
    }
    if (event->with == MEETS_STEEL) {
        Fighter *both[2] = { who, whom };
        for (int32_t k = 0; k < 2; k++) {
            Fighter *f = both[k], *o = both[1 - k];
            const bool in_cut = f->phase == PHASE_CUT || f->phase == PHASE_THROUGH;
            if (event->impulse_ns < THROWN_OFF_NS || !in_cut || f->move == MOVE_PARRY) {
                continue;
            }
            if (o->move == MOVE_PARRY && o->phase != PHASE_RECOVER) { /* thrown off: open */
                enter(f, PHASE_REELS, THROWN_OFF_S);
                o->parried_steps = 0;
                enter(o, PHASE_RECOVER, 0.5f * move_phase_s(MOVE_PARRY, PHASE_RECOVER));
            } else {
                enter(f, PHASE_RECOVER, move_phase_s(f->move, PHASE_RECOVER));
            }
        }
        return;
    }
    const bool in_cut = who->phase == PHASE_CUT || who->phase == PHASE_THROUGH;
    if ((event->with != MEETS_BODY && event->with != MEETS_WOOD) || event->who == event->whom ||
        !in_cut || who->has_hit || whom->make.legend || who->move == MOVE_PARRY ||
        whom->phase == PHASE_FALLS || event->impulse_ns < HIT_LEAST_NS) {
        return;
    }
    who->has_hit = true;
    const float gives = HIT_BODY * event->impulse_ns / whom->make.body_kg;
    whom->hips_mps.x -= event->normal.x * gives;
    whom->hips_mps.y -= event->normal.y * gives;
    const float high = event->at.z - whom->hips.z;
    whom->lean_ps.x -= 4 * high * event->normal.x * gives;
    whom->lean_ps.y -= 4 * high * event->normal.y * gives;
    const bool on_limb = event->with == MEETS_BODY && event->part >= SOLID_ARM;
    whom->poise -= HIT_COSTS * event->impulse_ns * (on_limb ? 0.5f : 1) / whom->make.firm;
    enter(whom, PHASE_REELS, REELS_S);
}

static void falls(Fighter *f, const Terrain *terrain, float dt_s) {
    if (f->rises) {
        Vec3 prev_all[JOINT_COUNT];
        const BodyAxes head_was = f->body.head_prev;
        memcpy(prev_all, f->body.prev, sizeof prev_all);
        rises(f, terrain, dt_s);
        memcpy(f->body.prev, prev_all, sizeof prev_all);
        f->body.head_prev = head_was;
        return;
    }
    Vec3 prev[JOINT_COUNT];
    const BodyAxes head = f->body.head_prev;
    memcpy(prev, f->body.prev, sizeof prev);
    const Vec3 hips = f->body.joint[JOINT_PELVIS];
    fall_step(&f->fall, &f->body, terrain_height(terrain, hips.x, hips.y), dt_s);
    if (f->fall.hit_mps > f->lands_mps) { /* of all parts of the step the hardest */
        f->lands_mps = f->fall.hit_mps;
        f->lands = f->fall.hit;
    }
    memcpy(f->body.prev, prev, sizeof prev); /* of the whole step, not of this part */
    f->body.head_prev = head;
    f->hips = f->body.joint[JOINT_PELVIS];
}

uint32_t fight_hash(const Fight *fight) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &fight->step, sizeof fight->step);
    for (int32_t i = 0; i < fight->count; i++) {
        const Fighter *f = &fight->all[i];
        const int32_t state[] = { (int32_t)f->move, (int32_t)f->phase, (int32_t)f->sword.where };
        const Vec3 sword[] = { f->sword.pose.guard, f->sword.pose.axes.fwd, f->sword.pose.axes.up,
                               f->sword.vel_mps, f->sword.spin_radps };
        hash = fnv1a_bytes(hash, state, sizeof state);
        hash = fnv1a_bytes(hash, &f->phase_s, sizeof f->phase_s);
        hash = fnv1a_bytes(hash, &f->poise, sizeof f->poise);
        hash = fnv1a_bytes(hash, f->body.joint, sizeof f->body.joint);
        hash = fnv1a_bytes(hash, sword, sizeof sword);
    }
    return hash;
}
