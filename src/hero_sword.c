#include "hero_sword.h"

#include <math.h>
#include <string.h>

#include "clock.h"
#include "fnv.h"
#include "glide.h"
#include "hero_sword_hold.h"
#include "hero_sword_place.h"

/* A key is answered at once: what she did before begins to go over into the new move with this
 * speed already, in its whole ways per gather_s. */
#define PRESS_KICK 1.2f

#define LEAST_JERK_PEAK \
    1.875f /* a way of least jerk is so much faster at its middle than on average */

/* so long after a blow that took all its energy the blade would be at full speed again: about the
 * time of a cut, in which her body gave it that energy */
#define PACE_REGAIN_S 0.3f

/* so long after a strike the blade is still nearer to where it was stopped than on guard */
#define STOPPED_STEPS 24

/* so long a blow waits for room while she makes none, that is goes no faster than this */
#define WAITS_S 0.1f
#define GAINS_MPS 0.1f

/* Into a low cut she steps quickly, and no foot leaves the ground any more when it could not be
 * back before the blow. */
#define LUNGE_STRIDES_HZ 2.2f
#define LAST_LIFT_S 0.17f

/* Bent down over what lies on the ground: the arc of a cut straight down turns with her trunk, so
 * the blade is level, and at its fastest, a hand over the ground. */
#define STOOP_LEAN 0.95f /* tangent */
#define STOOP_SINK_M 0.42f
#define STOOPS_IN_S 0.09f
#define STOOPS_UNTIL_S 0.62f /* of the move; the blow lands at 0.42 */

/* From the ground up: in a cut each part of her starts and ends its turn after the one below it, as
 * shares of the cut's time. */
static const float CUT_FROM[SWORD_CHANNELS] = {
    [SWORD_ARM] = 0.10f,  [SWORD_REACH] = 0.10f,
    [SWORD_BLADE] = 0.16f, [SWORD_CHEST] = 0.06f,
    /* a hand lets go only when the blade is through */
    [SWORD_LEFT] = 0.70f, [SWORD_LEFT_MOUTH] = 0.70f
};
static const float CUT_TO[SWORD_CHANNELS] = { 0.95f, 0.95f, 1.0f, 0.62f, 0.80f, 0.8f, 0.8f,
                                              0.8f,  1,     1,    1,     1,     1 };

static void note_keys(HeroSword *sword, const Input *in);
static SwordMoveId wished(const HeroSword *sword, bool running);
static bool may_break_off(const HeroSword *sword);
static bool lasts_with_key(SwordMoveId move);
static SwordMoveId after(const HeroSword *sword, bool running);
static void pay_for_cuts(HeroSword *sword, float dt_s);
static void posture(const SwordMove *move, float time_s, float *out_channel);
static bool is_angle(int32_t channel);

void hero_sword_put_on(HeroSword *sword, const Skeleton *body) {
    const SwordMove *moves = sword->moves;
    memset(sword, 0, sizeof *sword);
    sword->moves = moves;
    sword->gather_s = hero_sword_move(sword, MOVE_SHEATHED)->gather_s;
    sword->pace = 1;
    sword->ground.up = (Vec3){ 0, 0, 1 };
    sword->inside = COLLIDER_NONE;
    sword->steps_since_strike = SWORD_TRAIL_STEPS;
    posture(hero_sword_move(sword, MOVE_SHEATHED), 0, sword->channel);
    hero_sword_lay_in(sword, body);
}

void hero_sword_step(HeroSword *sword, const Input *in, bool running, float dt_s) {
    note_keys(sword, in);
    sword->begun = false;
    sword->steps_in = vec2_len(in->move) == 0;
    pay_for_cuts(sword, dt_s);
    if (sword->stuck_s > 0) {
        sword->stuck_s = fmaxf(sword->stuck_s - dt_s, 0);
        if (sword->stuck_s > 0) { /* her trunk waits as it is; her legs do not */
            memset(sword->rate, 0, sizeof sword->rate);
            return;
        }
        sword->blow_is_over = true;
    }
    const SwordMoveId by_itself = after(sword, running);
    if (sword->wish != WISH_NONE && may_break_off(sword)) {
        hero_sword_begin(sword, wished(sword, running), PRESS_KICK);
        /* from the sheath she draws first, and then cuts low or raises it */
        const bool draws =
            sword->move == MOVE_DRAW && (sword->wish == WISH_LOW_CUT || sword->wish == WISH_RAISE);
        sword->wish = draws ? sword->wish : WISH_NONE;
    } else if (by_itself != sword->move) {
        hero_sword_begin(sword, by_itself, 0);
    }
    sword->time_s += dt_s * sword->pace;

    const SwordMove *move = hero_sword_move(sword, sword->move);
    const bool is_down = sword->move == MOVE_OVERHEAD_CUT && sword->stoops &&
                         sword->time_s < STOOPS_UNTIL_S && !sword->blow_is_over;
    sword->stooped += ((float)is_down - sword->stooped) * fminf(dt_s / STOOPS_IN_S, 1);
    float channel[SWORD_CHANNELS];
    posture(move, sword->time_s, channel);
    for (int32_t i = 0; i < SWORD_CHANNELS; i++) {
        if (i > SWORD_BLADE) { /* the first three place the free sword: hero_sword_hold.c */
            channel[i] +=
                hero_sword_left_over(sword, sword->left_over[i], sword->left_over_rate[i]);
        }
        sword->rate[i] = (channel[i] - sword->channel[i]) / dt_s;
        sword->channel[i] = channel[i];
    }
}

float hero_sword_step_m(const HeroSword *sword) {
    return sword->begun ? hero_sword_move(sword, sword->move)->step_m : 0;
}

bool hero_sword_in_cut(const HeroSword *sword) {
    const bool cuts = sword->move == MOVE_DRAW || hero_sword_move(sword, sword->move)->cut_key > 0;
    return cuts && !sword->blow_is_over;
}

SwordReach hero_sword_reach(const HeroSword *sword) {
    const SwordReach reach = hero_sword_move(sword, sword->move)->reach;
    const float from_s = reach.from_s - sword->time_s;
    return sword->blow_is_over || from_s <= 0
               ? (SwordReach){ 0, 0, 0 }
               : (SwordReach){ reach.far_m, from_s, reach.to_s - sword->time_s };
}

void hero_sword_wait(HeroSword *sword, float goes_mps) {
    const SwordMove *move = hero_sword_move(sword, sword->move);
    if (move->cut_key == 1) { /* nothing goes before it in which she could wait */
        hero_sword_begin(sword, MOVE_FALLING_CUT, 0);
        return;
    }
    const float from_s = move->keys[move->cut_key > 0 ? move->cut_key - 1 : 1].at_s;
    const float went_s = SIM_DT_S * sword->pace;
    const bool begins = sword->time_s > from_s && sword->time_s - went_s <= from_s;
    if (begins && sword->waited_s < WAITS_S) {
        sword->time_s -= went_s;
        sword->waited_s += fabsf(goes_mps) > GAINS_MPS ? 0 : SIM_DT_S;
    }
}

HeroStance hero_sword_stance(const HeroSword *sword) {
    const float *channel = sword->channel;
    const SwordMove *move = hero_sword_move(sword, sword->move);
    const bool lunges = move->hands_low_m > 0 && hero_sword_in_cut(sword);
    const bool steps_in = sword->steps_in && move->lands_s > 0 && !sword->blow_is_over;
    const float blow_s = move->keys[move->cut_key > 0 ? move->cut_key - 1 : 0].at_s;
    return (HeroStance){ .pelvis_rad = channel[SWORD_PELVIS],
                         .chest_rad = channel[SWORD_CHEST],
                         .lean = channel[SWORD_LEAN] + STOOP_LEAN * sword->stooped,
                         .sink_m = channel[SWORD_SINK] + (STOOP_SINK_M + sword->lower_m) * sword->stooped,
                         .split_m = channel[SWORD_SPLIT],
                         .steady = clampf(channel[SWORD_RIGHT], 0, 1),
                         .upright = hero_sword_in_cut(sword),
                         .strides_hz = lunges ? LUNGE_STRIDES_HZ : 0,
                         .lunge_in_s = steps_in ? move->lands_s - sword->time_s : 0,
                         .slides = sword->move == MOVE_GUARD && move->moment,
                         .keeps_split = steps_in || (sword->move == MOVE_GUARD && move->moment),
                         .stands_fast = lunges && sword->time_s > blow_s - LAST_LIFT_S };
}

float hero_sword_left_over(const HeroSword *sword, float at_first, float rate) {
    const float part = (sword->time_s - sword->began_s) / sword->gather_s;
    const Glide from = { at_first, rate * sword->gather_s, 0 };
    return part < 1 ? glide_axis(from, 0, 0, part).at : 0;
}

/* What is on its way to the new move already is kicked by so much less: keys pressed one right
 * after the other do not add up. */
float hero_sword_kick(const HeroSword *sword, float way_by_rate, float way_sq) {
    return clampf(sword->kick + way_by_rate / fmaxf(way_sq, 1e-9f), 0, sword->kick);
}

/* field by field; the sweep and the trail follow from the rest and her joints */
uint32_t hero_sword_hash(const HeroSword *s) {
    const uint8_t flags = (uint8_t)((s->wish & 3) | s->move << 2 | (s->mows_back ? 1 << 6 : 0) |
                                    (s->blow_is_over ? 1 << 7 : 0));
    const Vec3 ways[] = { s->held.base,
                          s->held.axes.fwd,
                          s->held.axes.up,
                          s->way,
                          s->way_rate,
                          s->turn,
                          s->turn_rate,
                          s->held_before.base,
                          s->sweep.tip,
                          s->sweep.prev_tip,
                          s->held_before.axes.fwd,
                          s->held_before.axes.up,
                          s->stuck_at };
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &flags, sizeof flags);
    if (s->next_learnt != MOVE_SHEATHED) {
        hash = fnv1a_bytes(hash, &s->next_learnt, sizeof s->next_learnt);
    }
    if (s->holds_end) {
        hash = fnv1a_bytes(hash, &s->holds_end, sizeof s->holds_end);
    }
    if (s->wish >= WISH_PARRY) { /* they have no room in the flags */
        hash = fnv1a_bytes(hash, &s->wish, sizeof s->wish);
    }
    const float times[] = { s->time_s,        s->began_s,    s->gather_s,
                            s->pace,          s->stuck_s,    s->cut.energy_j,
                            s->cut.claimed_j, s->raised_rad, s->waited_s };
    hash = fnv1a_bytes(hash, times, sizeof times);
    hash = fnv1a_bytes(hash, &s->inside, sizeof s->inside);
    hash = fnv1a_bytes(hash, &s->steps_since_strike, sizeof s->steps_since_strike);
    hash = fnv1a_bytes(hash, s->channel, sizeof s->channel);
    hash = fnv1a_bytes(hash, s->rate, sizeof s->rate);
    hash = fnv1a_bytes(hash, s->left_over, sizeof s->left_over);
    hash = fnv1a_bytes(hash, s->left_over_rate, sizeof s->left_over_rate);
    return fnv1a_bytes(hash, ways, sizeof ways);
}

static void note_keys(HeroSword *sword, const Input *in) {
    const bool away = sword->move == MOVE_SHAKE_OFF || sword->move == MOVE_SHEATHE ||
                      sword->move == MOVE_SHEATHED;
    sword->raises = in->held[ACT_CALL_RAIN];
    if (sword->wish == WISH_RAISE && !sword->raises) {
        sword->wish = WISH_NONE;
    }
    if (in->pressed[ACT_ATTACK]) {
        sword->wish = in->held[ACT_CROUCH] ? WISH_LOW_CUT : WISH_CUT;
    } else if (in->pressed[ACT_SHEATHE] && !away) {
        const bool parries =
            in->held[ACT_CROUCH] && hero_sword_move(sword, MOVE_HIGH_PARRY)->moment;
        sword->wish = parries ? WISH_PARRY : WISH_SHEATHE;
    } else if (in->pressed[ACT_SEND_BOLT] && sword->rain_falls && !sword->raises && !away) {
        sword->wish = WISH_POINT;
    } else if (sword->raises && sword->wish == WISH_NONE && !lasts_with_key(sword->move)) {
        sword->wish = WISH_RAISE;
    }
}

static SwordMoveId wished(const HeroSword *sword, bool running) {
    const SwordMove *now = hero_sword_move(sword, sword->move);
    if (sword->wish == WISH_SHEATHE) {
        return MOVE_SHAKE_OFF;
    }
    if (sword->wish == WISH_PARRY) {
        return MOVE_HIGH_PARRY;
    }
    if (sword->wish == WISH_POINT) {
        return MOVE_POINTS;
    }
    /* the point has not found the mouth yet: no need to draw */
    const bool still_out = sword->move == MOVE_SHEATHE && sword->time_s < now->keys[1].at_s;
    if (sword->wish == WISH_LOW_CUT && !running && (still_out || now->next != MOVE_DRAW)) {
        return sword->mows_back ? MOVE_LOW_RETURN : MOVE_LOW_CUT;
    }
    const bool was_stopped = sword->move == MOVE_GUARD && sword->steps_since_strike < STOPPED_STEPS;
    if (sword->wish == WISH_RAISE && (still_out || now->next != MOVE_DRAW)) {
        return sword->rain_falls ? MOVE_SWEEPS_RAIN : MOVE_RAISED;
    }
    if (sword->blow_is_over || was_stopped) { /* from where the blade is, not round through her */
        const float falling_s = hero_sword_turn_s(sword, MOVE_FALLING_CUT);
        const float rising_s = hero_sword_turn_s(sword, MOVE_RISING_CUT);
        return falling_s <= rising_s ? MOVE_FALLING_CUT : MOVE_RISING_CUT;
    }
    const bool waits = sword->move == MOVE_GUARD || sword->move == MOVE_LOW_FINISH;
    if (waits && sword->stoops && hero_sword_move(sword, MOVE_OVERHEAD_CUT)->moment) {
        return MOVE_OVERHEAD_CUT;
    }
    if (waits && sword->next_learnt != MOVE_SHEATHED) {
        return sword->next_learnt;
    }
    return still_out ? MOVE_FALLING_CUT : now->next;
}

/* What she does now is not cut off: its distance from the new move, with the speed it has, dies
 * away along the way of least jerk (Bollo 2018 calls it inertialization). */
void hero_sword_begin(HeroSword *sword, SwordMoveId id, float kick) {
    const SwordMove *move = hero_sword_move(sword, id);
    float first[SWORD_CHANNELS];
    posture(move, 0, first);
    sword->gather_s = fmaxf(move->gather_s, LEAST_JERK_PEAK * hero_sword_turn_s(sword, id));
    sword->began_s = sword->time_s = move->gather_s - sword->gather_s;
    sword->kick = kick / sword->gather_s;
    for (int32_t i = 0; i < SWORD_CHANNELS; i++) {
        sword->left_over[i] = sword->channel[i] - first[i];
        const float left = sword->left_over[i], rate = sword->rate[i];
        sword->left_over_rate[i] = rate - left * hero_sword_kick(sword, left * rate, left * left);
    }
    memcpy(sword->channel, first, (SWORD_BLADE + 1) * sizeof first[0]); /* the free sword */
    sword->move = id;
    /* until she does something else with it, low cuts go to and fro */
    sword->mows_back = id == MOVE_LOW_CUT || (id == MOVE_GUARD && sword->mows_back);
    if (move->moment && move->cut_key > 0) {
        sword->next_learnt = move->next;
    }
    sword->begun = true;
    sword->pace = 1;
    sword->blow_is_over = false;
    sword->waited_s = 0;
    sword->inside = COLLIDER_NONE;
}

/* a cut under way is finished before the next thing, and a sword is drawn whole */
static bool may_break_off(const HeroSword *sword) {
    const SwordMove *move = hero_sword_move(sword, sword->move);
    if (sword->blow_is_over) {
        return true;
    }
    if (move->cut_key == 0) {
        const bool is_out = sword->time_s >= move->over_s;
        const bool may_wait = sword->wish == WISH_LOW_CUT || sword->wish == WISH_RAISE;
        return sword->move != MOVE_DRAW || (may_wait && is_out);
    }
    const bool only_gathers = sword->time_s < move->keys[move->cut_key - 1].at_s;
    return sword->time_s >= move->keys[move->cut_key].at_s ||
           (only_gathers && (sword->wish == WISH_SHEATHE || sword->wish == WISH_PARRY));
}

/* her power over the rain: let go too early, it is broken off */
static bool lasts_with_key(SwordMoveId move) {
    return move == MOVE_RAISED || move == MOVE_SWEEPS_RAIN;
}

/* what comes by itself */
static SwordMoveId after(const HeroSword *sword, bool running) {
    const SwordMove *move = hero_sword_move(sword, sword->move);
    const bool finishes = move->cut_key > 0 || sword->move == MOVE_LOW_FINISH;
    const bool holds = sword->holds_end && sword->steps_in && finishes;
    if (holds && move->waits_in && !sword->blow_is_over && sword->time_s >= move->over_s) {
        return move->waits_in;
    }
    if (lasts_with_key(sword->move) && sword->raises) {
        return sword->move;
    }
    const bool walks_on = sword->move == MOVE_LOW_FINISH && !sword->steps_in;
    const bool let_go = lasts_with_key(sword->move);
    const bool is_over = sword->blow_is_over || (sword->time_s >= move->over_s && !holds);
    const bool ends = is_over || walks_on || let_go;
    const SwordMoveId then = ends ? move->then : sword->move;
    if (then == MOVE_GUARD || then == MOVE_CARRY) {
        return running ? MOVE_CARRY : MOVE_GUARD;
    }
    return then;
}

/* What was cut in the last step took its energy out of the blow, and the speed goes with the root
 * of what is left; her body goes on driving it. With nothing left the blade is stuck. */
static void pay_for_cuts(HeroSword *sword, float dt_s) {
    BladeCut *cut = &sword->cut;
    if (cut->claimed_j > 0) {
        const float left = 1 - cut->claimed_j / cut->energy_j;
        cut->claimed_j = 0;
        if (left <= 0) {
            hero_sword_stick(sword, cut->energy_j);
        }
        sword->pace *= sqrtf(fmaxf(left, 0));
    }
    sword->pace = sqrtf(fminf(sword->pace * sword->pace + dt_s / PACE_REGAIN_S, 1));
}

/* the move's own channels at a time: from key to key along the way of least jerk */
static void posture(const SwordMove *move, float time_s, float *out_channel) {
    int32_t to = 1;
    while (to < move->count && time_s >= move->keys[to].at_s) {
        to++;
    }
    const SwordKey *a = &move->keys[to - 1], *b = to < move->count ? &move->keys[to] : a;
    const float part = b == a ? 0 : (time_s - a->at_s) / (b->at_s - a->at_s);
    const bool cuts = to == move->cut_key;
    for (int32_t i = 0; i < SWORD_CHANNELS; i++) {
        const float from = cuts ? CUT_FROM[i] : 0, end = cuts ? CUT_TO[i] : 1;
        const float s = clampf((part - from) / (end - from), 0, 1);
        const float at = glide_axis((Glide){ a->channel[i], 0, 0 }, b->channel[i], 0, s).at;
        out_channel[i] = is_angle(i) ? at * RAD_PER_DEG : at;
    }
    if (move->moment) {
        const SwordMoment at = hero_sword_moment(move, time_s);
        out_channel[SWORD_PELVIS] = at.pelvis_rad;
        out_channel[SWORD_CHEST] = at.chest_rad;
        out_channel[SWORD_LEAN] = at.lean;
    }
}

static bool is_angle(int32_t channel) {
    return channel == SWORD_ARM || channel == SWORD_BLADE || channel == SWORD_PELVIS ||
           channel == SWORD_CHEST;
}
