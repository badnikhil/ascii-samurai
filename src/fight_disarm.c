/* fight_disarm: the sword out of his hands. It flies, sticks in the ground, and he may come for it:
 * then it follows his right hand out of the ground and up into his guard. */
#include "fighter_parts.h"

#define TWO_TURNS_S 0.8f /* a flight as long as that */
#define TREMBLES_S 1.2f
#define TAKES_BELOW_MPS 0.35f
#define BENDS_LEAST_M 0.10f
#define BENDS_MOST_M 0.38f /* the short sword stands low */
#define BENDS_MORE_M 0.08f /* than his arm lacks */
#define HAND_COMES 0.25f   /* of BENDS_S: then his hand sets out */
#define DRAWS_MORE_M 0.04f /* than it sticks in */
#define DRAWS_AWAY_M 0.12f
#define ARM_DRAWS 0.97f /* of what his arm is long: farther he does not hold it */
#define TO_GUARD_S 0.55f

static void flies(Fight *fight, int32_t which, float dt_s);
static void sticks(Fight *fight, int32_t which);
static void is_drawn(Fighter *f, float dt_s);

void fighter_put_sword(Fighter *f, SwordWhere where) {
    f->sword.where = where;
    f->sword.since_s = 0;
    f->sword.vel_mps = f->sword.spin_radps = (Vec3){ 0, 0, 0 };
}

void fight_disarm(Fight *fight, int32_t who, Vec3 sticks_at, float flight_s) {
    Fighter *f = &fight->all[who];
    const int32_t turns = flight_s > TWO_TURNS_S ? 2 : 1;
    sword_flight_begin(&f->sword.flight, &f->sword.pose, f->make.blade_m, sticks_at, flight_s,
                       turns);
    fighter_put_sword(f, SWORD_FLIES);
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
    const float lacks_m = vec3_len(vec3_sub(hilt, f->body.joint[JOINT_SHOULDER + SIDE_RIGHT])) -
                          ARM_MOST * arm_m_of(f);
    const bool stands = hypotf(f->hips_mps.x, f->hips_mps.y) < TAKES_BELOW_MPS;
    if (f->sword.where != SWORD_LIES || f->phase != PHASE_GUARD || !stands ||
        lacks_m > BENDS_MOST_M) {
        return false;
    }
    f->bends_m = clampf(lacks_m + BENDS_MORE_M, BENDS_LEAST_M, BENDS_MOST_M);
    f->flight_ends = f->sword.pose;
    fighter_put_sword(f, SWORD_TAKEN);
    return true;
}

void fighter_sword_elsewhere(Fight *fight, int32_t which, float dt_s) {
    Fighter *f = &fight->all[which];
    if (f->sword.where == SWORD_FLIES) {
        flies(fight, which, dt_s);
    } else if (f->sword.where == SWORD_TAKEN) {
        is_drawn(f, dt_s);
    } else {
        f->sword.since_s += dt_s;
    }
}

static void flies(Fight *fight, int32_t which, float dt_s) {
    FighterSword *sword = &fight->all[which].sword;
    const float was_s = sword->since_s, flies_s = sword->flight.flight_s;
    sword->since_s += dt_s;
    sword->pose = sword_flight_pose(&sword->flight, sword->since_s);
    if (was_s < flies_s && sword->since_s >= flies_s) {
        sticks(fight, which);
    }
    if (sword->since_s > flies_s + TREMBLES_S) {
        fighter_put_sword(&fight->all[which], SWORD_LIES);
    }
}

static void sticks(Fight *fight, int32_t which) {
    const Fighter *f = &fight->all[which];
    const FighterSword *sword = &f->sword;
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
    fight_tell(fight, &event);
}

/* up along itself, and away from his legs */
static void is_drawn(Fighter *f, float dt_s) {
    FighterSword *sword = &f->sword;
    sword->since_s += dt_s;
    f->grip[SIDE_RIGHT] = shape_smooth(HAND_COMES * BENDS_S, REACHES_S, sword->since_s);
    const float share = shape_smooth(REACHES_S, REACHES_S + DRAWS_S, sword->since_s);
    const Vec3 at = f->flight_ends.guard, fwd = f->flight_ends.axes.fwd;
    const Vec2 off = vec2_norm((Vec2){ at.x - f->hips.x, at.y - f->hips.y });
    const Vec3 away = { DRAWS_AWAY_M * share * off.x, DRAWS_AWAY_M * share * off.y, 0 };
    const float draws_m = (SWORD_STICKS_M + DRAWS_MORE_M) * share;
    sword->pose.guard = vec3_add(vec3_sub(at, vec3_scale(fwd, draws_m)), away);
    /* and no farther from his shoulder than his arm is long */
    const Vec3 fist = vec3_sub(sword->pose.guard, vec3_scale(fwd, STANCE_RIGHT_GRIP_M));
    const Vec3 arm = vec3_sub(fist, f->body.joint[JOINT_SHOULDER + SIDE_RIGHT]);
    const float far_m = vec3_len(arm), most_m = ARM_DRAWS * (ARM_MOST * arm_m_of(f));
    const float over_m = fmaxf(far_m - most_m, 0);
    sword->pose.guard =
        vec3_sub(sword->pose.guard, vec3_scale(arm, share * over_m / fmaxf(far_m, 1e-3f)));
    if (sword->since_s > REACHES_S + DRAWS_S) {
        fighter_put_sword(f, SWORD_IN_HANDS);
        f->wants_was = sword->pose;
        fighter_enter(f, PHASE_RECOVER, TO_GUARD_S);
    }
}
