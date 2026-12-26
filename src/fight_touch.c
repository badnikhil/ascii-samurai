/* fight_touch: what comes back from the steel. Arms pass a blow on to the body, bodies give way to
 * her blade, and a cut that hits costs him who is hit. */
#include "clock.h"
#include "fighter_parts.h"

#define ARMS_PASS_ON_N 1400.0f /* arms give: no blow goes through them whole */
#define PUSH_LEANS 3.0f        /* for each metre it meets him over the hips */
#define PUSH_LOW_M 0.2f
#define PUSH_HIGH_M 0.7f
#define TRUNK_TURN_M2 0.022f /* the square of the radius his mass turns with */
#define PUSH_TURNS_RADPS 0.25f
#define YIELDS_FROM_M 0.0015f /* to a blade of the men; to hers at once */
#define YIELDS 0.5f
#define SHOVED_MPS 0.4f
#define STEPS_OFF_M 0.13f
#define STEPS_OFF_S 0.18f
#define LIMB_GIVES 0.8f /* of how deep the blade is, in each part of a step */
#define LIMB_MOST_M 0.008f
#define THROWN_OFF_NS 1.0f
#define THROWN_OFF_S 0.40f
#define PARRIED_WELL 0.5f /* of the time a recovery takes */
#define HIT_LEAST_NS 0.9f
#define HIT_BODY 5.0f /* a hit moves a body more than its impulse: he gives way */
#define HIT_LEANS 4.0f
#define HIT_COSTS 0.075f
#define HIT_LIMB 0.5f

typedef struct { /* where a blade is deepest in a body */
    Vec2 out;    /* over the ground, as far as it is deep */
    int32_t part;
} Deepest;

static void limbs_give_way(Fighter *f, const BladeShape *blade, const BodyShape *body, bool is_own);
static void limb_gives(Fighter *f, int32_t part, Vec3 by);
static Deepest deepest_in(const BladeShape *blade, const BodyShape *body);
static void gives_way(Fighter *f, const Deepest *deepest, bool is_hers, const Terrain *terrain);
static void steps_off(Fighter *f, int32_t side, Vec2 way, const Terrain *terrain);
static void add_event(Fight *fight, const FightEvent *event);
static void steel_met(Fight *fight, const FightEvent *event);
static void thrown_off(Fighter *f, Fighter *by);
static bool hurts(const Fight *fight, const FightEvent *event);
static void is_hit(Fighter *f, const FightEvent *event);

void fighter_takes_push(Fighter *f, const SteelFighter *steel) {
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
    f->lean_ps = vec2_add(f->lean_ps,
                          vec2_scale(push, PUSH_LEANS * clampf(over_m, -PUSH_LOW_M, PUSH_HIGH_M)));
    f->chest_radps +=
        clampf(steel->turn_ns_m / (TRUNK_TURN_M2 * kg), -PUSH_TURNS_RADPS, PUSH_TURNS_RADPS);
}

void fight_give_way(Fight *fight, const SteelFighter steel[], const Terrain *terrain) {
    for (int32_t i = 0; i < fight->count; i++) {
        const BladeShape blade = blade_shape(&steel[i].pose, steel[i].long_m);
        for (int32_t k = 0; !steel[i].is_loose && k < fight->count; k++) {
            Fighter *f = &fight->all[k];
            if (f->phase == PHASE_FALLS) {
                limbs_give_way(f, &blade, &steel[k].body, k == i);
            } else if (k != i && !f->make.legend) {
                const Deepest deepest = deepest_in(&blade, &steel[k].body);
                gives_way(f, &deepest, steel[i].is_hers, terrain);
            }
        }
    }
}

/* Limp flesh that comes down on a blade goes off it and round it: a limb by itself, so that breast
 * and arm open where a blade is between them. */
static void limbs_give_way(Fighter *f, const BladeShape *blade, const BodyShape *body,
                           bool is_own) {
    const bool is_near = !blade_misses_body(blade, body, 0);
    for (int32_t i = 0; is_near && i < SOLID_COUNT; i++) {
        const Rounded *part = &body->part[i];
        const bool holds_it = is_own && i >= SOLID_ARM && i < SOLID_THIGH;
        if (holds_it || blade_misses(blade, part->a, part->b, part->radius_m, 0)) {
            continue;
        }
        for (int32_t piece = 0; piece < BLADE_PIECES; piece++) {
            const BladeGap gap = blade_to_part(blade, piece, part);
            if (gap.gap_m < 0) {
                limb_gives(f, i,
                           vec3_scale(gap.normal, fmaxf(LIMB_GIVES * gap.gap_m, -LIMB_MOST_M)));
            }
        }
    }
}

static void limb_gives(Fighter *f, int32_t part, Vec3 by) {
    Fall *limbs = f->rises ? &f->rise.limbs : &f->fall;
    for (int32_t end = 0; end < 2; end++) {
        const int32_t joint = SOLID_ENDS[part][end];
        limbs->at[joint] = vec3_add(limbs->at[joint], by);
        limbs->was[joint] = vec3_add(limbs->was[joint], by); /* it is moved, not thrown */
        f->body.joint[joint] = vec3_add(f->body.joint[joint], by);
        f->rise.pelvis.x += f->rises ? by.x : 0; /* he gets up beside it */
        f->rise.pelvis.y += f->rises ? by.y : 0;
    }
}

static Deepest deepest_in(const BladeShape *blade, const BodyShape *body) {
    Deepest deepest = { { 0, 0 }, 0 };
    const bool is_near = !blade_misses_body(blade, body, 0);
    for (int32_t i = 0; is_near && i < SOLID_COUNT; i++) {
        const Rounded *part = &body->part[i];
        if (blade_misses(blade, part->a, part->b, part->radius_m, 0)) {
            continue;
        }
        for (int32_t piece = 0; piece < BLADE_PIECES; piece++) {
            const BladeGap gap = blade_to_part(blade, piece, part);
            if (gap.gap_m < 0 && -gap.gap_m > vec2_len(deepest.out)) {
                const Vec2 way = vec2_norm((Vec2){ -gap.normal.x, -gap.normal.y });
                deepest = (Deepest){ vec2_scale(way, -gap.gap_m), i };
            }
        }
    }
    return deepest;
}

/* A body that touches a blade is pushed off it, on its feet. */
static void gives_way(Fighter *f, const Deepest *deepest, bool is_hers, const Terrain *terrain) {
    if (vec2_len(deepest->out) <= (is_hers ? 0 : YIELDS_FROM_M)) {
        return;
    }
    const Vec2 way = vec2_norm(deepest->out);
    const float shoves = is_hers ? fmaxf(SHOVED_MPS - goes_mps(f, way), 0) : 0;
    const float gives = is_hers ? 1 : YIELDS;
    if (is_hers && deepest->part >= SOLID_SHANK) {
        steps_off(f, deepest->part - SOLID_SHANK, way, terrain);
    }
    f->hips.x += gives * deepest->out.x;
    f->hips.y += gives * deepest->out.y;
    f->hips_mps.x += way.x * shoves;
    f->hips_mps.y += way.y * shoves;
    fighter_pose_body(f);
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

/* ---- what met ---- */

void fight_tell(Fight *fight, const FightEvent *event) {
    add_event(fight, event);
    if (event->with == MEETS_STEEL) {
        steel_met(fight, event);
    } else if (hurts(fight, event)) {
        fight->all[event->who].has_hit = true;
        is_hit(&fight->all[event->whom], event);
    }
}

/* one for each pair and step: the hardest place, all of the impulse */
static void add_event(Fight *fight, const FightEvent *event) {
    const int32_t same = fight_event_same(fight->event, fight->event_count, event);
    if (same < fight->event_count) {
        const float sum = fight->event[same].impulse_ns + event->impulse_ns;
        if (event->impulse_ns > fight->event[same].impulse_ns) {
            fight->event[same] = *event;
        }
        fight->event[same].impulse_ns = sum;
    } else if (same < FIGHT_EVENTS_MAX) {
        fight->event[fight->event_count++] = *event;
    }
}

static void steel_met(Fight *fight, const FightEvent *event) {
    Fighter *who = &fight->all[event->who], *whom = &fight->all[event->whom];
    if (who->make.legend || whom->make.legend) { /* against hers he gets no farther */
        Fighter *f = who->make.legend ? whom : who;
        f->pressed = is_cutting(f);
        return;
    }
    if (event->impulse_ns >= THROWN_OFF_NS) {
        thrown_off(who, whom);
        thrown_off(whom, who);
    }
}

/* out of his cut; by a parry so far that he is open */
static void thrown_off(Fighter *f, Fighter *by) {
    if (!is_cutting(f) || f->move == MOVE_PARRY) {
        return;
    }
    if (by->move == MOVE_PARRY && by->phase != PHASE_RECOVER) {
        fighter_enter(f, PHASE_REELS, THROWN_OFF_S);
        by->parried_steps = 0;
        fighter_enter(by, PHASE_RECOVER, PARRIED_WELL * move_phase_s(MOVE_PARRY, PHASE_RECOVER));
    } else {
        fighter_enter(f, PHASE_RECOVER, move_phase_s(f->move, PHASE_RECOVER));
    }
}

/* a cut that hits another for the first time, and hard enough */
static bool hurts(const Fight *fight, const FightEvent *event) {
    const Fighter *who = &fight->all[event->who], *whom = &fight->all[event->whom];
    const bool on_him = (event->with == MEETS_BODY || event->with == MEETS_WOOD) && who != whom;
    const bool by_cut = is_cutting(who) && who->move != MOVE_PARRY && !who->has_hit;
    return on_him && by_cut && !whom->make.legend && whom->phase != PHASE_FALLS &&
           event->impulse_ns >= HIT_LEAST_NS;
}

static void is_hit(Fighter *f, const FightEvent *event) {
    const float gives = HIT_BODY * event->impulse_ns / f->make.body_kg;
    f->hips_mps.x -= event->normal.x * gives;
    f->hips_mps.y -= event->normal.y * gives;
    const float high = event->at.z - f->hips.z;
    f->lean_ps.x -= HIT_LEANS * high * event->normal.x * gives;
    f->lean_ps.y -= HIT_LEANS * high * event->normal.y * gives;
    const bool on_limb = event->with == MEETS_BODY && event->part >= SOLID_ARM;
    f->poise -= HIT_COSTS * event->impulse_ns * (on_limb ? HIT_LIMB : 1) / f->make.firm;
    fighter_enter(f, PHASE_REELS, REELS_S);
}
