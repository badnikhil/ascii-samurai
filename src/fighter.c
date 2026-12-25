#include "fighter.h"

#include <string.h>

#include "fighter_parts.h"
#include "fnv.h"

#define FREE_FROM 0.6f     /* of the recovery */
#define REACH_ARMS_M 0.60f /* for arms like hers */
#define REACH_BLADE 0.80f
#define PUSH_LEANS 0.8f
#define HURRY_LEAST 0.85f /* of the pace of a move, when he is calm */
#define HURRY_ADDS 0.3f
#define HOLDS_AT 0.999f /* of a phase that he does not end */
#define BREAKS_OFF 0.5f /* of the time a recovery takes */

static void begin_step(Fight *fight, const FighterWish wish[]);
static void step_part(Fight *fight, const Terrain *terrain, float part_s);
static void swords_move(Fight *fight, float part_s);
static void take_steel(Fight *fight, const SteelFighter steel[]);
static void phases(Fight *fight, int32_t which, float dt_s);
static void goes_down(Fight *fight, int32_t which);
static void phase_ends(Fighter *f);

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
    f->hips = hips_over(f, terrain, at);
    fight_feet_begin(f->foot, &make->build, terrain, at, face_rad);
    fight_look_begin(&f->look, face_rad);
    f->grip[SIDE_LEFT] = f->grip[SIDE_RIGHT] = 1;
    f->from = f->wants = f->rests = move_posture(POSTURE_MIDDLE);
    f->chest_rad = f->wants.chest_rad;
    fighter_pose_body(f); /* the hands go from the neck, and the arms from the hands */
    f->sword.pose = fighter_in_world(f, &f->wants);
    f->wants_was = f->sword.prev = f->sword.pose;
    fighter_pose_body(f);
    skeleton_begin_step(&f->body);
    return fight->count++;
}

void fight_push(Fight *fight, int32_t who, Vec2 mps) {
    Fighter *f = &fight->all[who];
    if (f->phase == PHASE_FALLS || f->make.legend) {
        return;
    }
    f->pressed = false;
    f->hips_mps.x += mps.x;
    f->hips_mps.y += mps.y;
    f->lean_ps = vec2_add(f->lean_ps, vec2_scale(mps, PUSH_LEANS));
    fighter_enter(f, PHASE_REELS, REELS_S);
}

bool fighter_is_free(const Fighter *f) {
    return f->sword.where == SWORD_IN_HANDS &&
           (f->phase == PHASE_GUARD ||
            (f->phase == PHASE_RECOVER && f->phase_s >= FREE_FROM * f->phase_long_s));
}

float fighter_reach_m(const Fighter *f) {
    return size_of(f) * REACH_ARMS_M + REACH_BLADE * f->make.blade_m;
}

/* ---- a step ---- */

void fight_step(Fight *fight, const FighterWish wish[], const Terrain *terrain, float dt_s) {
    bool touched[MEETS_FINGERS + 1][FIGHTERS_MAX][FIGHTERS_MAX];
    memcpy(touched, fight->touches, sizeof touched);
    begin_step(fight, wish);
    Fighter still[FIGHTERS_MAX];
    memcpy(still, fight->all, sizeof still);
    for (int32_t part = 0; part < FIGHT_PARTS; part++) {
        step_part(fight, terrain, dt_s / FIGHT_PARTS);
    }
    for (int32_t i = 0; i < fight->count; i++) {
        fight->all[i] = still[i].wish.frozen ? still[i] : fight->all[i];
    }
    for (int32_t i = 0; i < fight->event_count; i++) {
        FightEvent *event = &fight->event[i];
        event->is_new = !touched[event->with][event->who][event->whom];
        fight->touches[event->with][event->who][event->whom] = true;
    }
}

static void begin_step(Fight *fight, const FighterWish wish[]) {
    memset(fight->touches, 0, sizeof fight->touches);
    fight->event_count = 0;
    fight->step++;
    for (int32_t i = 0; i < fight->count; i++) {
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
}

static void step_part(Fight *fight, const Terrain *terrain, float part_s) {
    const int32_t count = fight->count;
    FightBefore before;
    fight_remember(&before, fight, terrain, part_s);
    for (int32_t i = 0; i < count; i++) {
        const float his_s = part_s * pace_of(&fight->all[i]);
        phases(fight, i, his_s);
        fighter_body_moves(fight, i, terrain, his_s);
    }
    fighters_apart(fight);
    for (int32_t i = 0; i < count; i++) {
        Fighter *f = &fight->all[i];
        if (f->phase == PHASE_FALLS) {
            fighter_falls(fight, i, terrain, part_s * pace_of(f));
        } else {
            fighter_pose_body(f);
        }
    }
    swords_move(fight, part_s);
    SteelFighter steel[FIGHTERS_MAX];
    for (int32_t i = 0; i < count; i++) {
        steel[i] = fighter_steel(&fight->all[i], before.joint[i], terrain, part_s);
    }
    FightEvent event[FIGHT_EVENTS_MAX];
    const int32_t events = fight_steel_part(steel, count, event, 0, FIGHT_EVENTS_MAX, part_s);
    take_steel(fight, steel);
    fight_give_way(fight, steel, terrain);
    fight_hold_back(fight, &before, terrain, part_s);
    for (int32_t i = 0; i < events; i++) {
        fight_tell(fight, &event[i]);
    }
}

static void swords_move(Fight *fight, float part_s) {
    for (int32_t i = 0; i < fight->count; i++) {
        Fighter *f = &fight->all[i];
        const float his_s = part_s * pace_of(f);
        if (f->sword.where != SWORD_IN_HANDS) {
            fighter_sword_elsewhere(fight, i, his_s);
        } else if (f->phase == PHASE_FALLS) {
            fighter_sword_drops(f, his_s);
        } else {
            fighter_hands_move(fight, i, his_s);
        }
    }
}

/* the swords are where the steel let them go */
static void take_steel(Fight *fight, const SteelFighter steel[]) {
    for (int32_t i = 0; i < fight->count; i++) {
        Fighter *f = &fight->all[i];
        const float pace = 1 / pace_of(f);
        f->sword.pose = steel[i].pose;
        f->sword.vel_mps = vec3_scale(steel[i].vel_mps, pace);
        f->sword.spin_radps = vec3_scale(steel[i].spin_radps, pace);
        fighter_takes_push(f, &steel[i]);
        if (f->phase != PHASE_FALLS) {
            fighter_pose_body(f);
        }
    }
}

/* ---- what he is about ---- */

void fighter_enter(Fighter *f, FighterPhase phase, float long_s) {
    f->from = phase == PHASE_WIND_UP ? f->wants : fighter_in_his_frame(f, &f->sword.pose);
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
        goes_down(fight, which);
        return;
    }
    if (f->pressed && is_cutting(f)) {
        return; /* he pushes on, and gets nowhere */
    }
    f->pressed = false;
    const bool in_move = f->phase == PHASE_WIND_UP || f->phase == PHASE_CUT;
    f->phase_s += dt_s * (in_move ? f->make.quick * (HURRY_LEAST + HURRY_ADDS * wish->hurry) : 1);
    if (wish->holds && in_move) {
        f->phase_s = fminf(f->phase_s, HOLDS_AT * f->phase_long_s);
    }
    if (f->phase == PHASE_WIND_UP && wish->breaks_off) {
        fighter_enter(f, PHASE_RECOVER, BREAKS_OFF * move_phase_s(f->move, PHASE_RECOVER));
    }
    if (fighter_is_free(f) && wish->move != MOVE_NONE) {
        f->move = wish->move;
        f->has_hit = false;
        fighter_enter(f, PHASE_WIND_UP, move_phase_s(f->move, PHASE_WIND_UP));
        return;
    }
    if (f->phase != PHASE_GUARD && f->phase_s >= f->phase_long_s) {
        phase_ends(f);
    }
}

static void goes_down(Fight *fight, int32_t which) {
    Fighter *f = &fight->all[which];
    f->phase = PHASE_FALLS;
    f->phase_s = 0;
    f->fell = true;
    fall_begin(&f->fall, &f->body, f->hips_mps, &f->make.build, fight_fall_seed(fight, which));
}

static void phase_ends(Fighter *f) {
    switch (f->phase) {
    case PHASE_WIND_UP:
    case PHASE_CUT: { /* the wish goes on in one swing: `from` is not needed on the way */
        const FighterPhase next = f->phase == PHASE_WIND_UP ? PHASE_CUT : PHASE_THROUGH;
        f->phase = next;
        f->phase_s = 0;
        f->phase_long_s = move_phase_s(f->move, next);
        break;
    }
    case PHASE_THROUGH:
        fighter_enter(f, PHASE_RECOVER, move_phase_s(f->move, PHASE_RECOVER));
        break;
    default:
        f->phase = PHASE_GUARD;
        f->phase_s = f->phase_long_s = 0;
        f->move = MOVE_NONE;
        break;
    }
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
