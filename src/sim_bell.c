#include "sim_bell.h"

#include "bell_tower.h"
#include "grass_shock.h"
#include "physics_constants.h"
#include "sim_boat.h"
#include "villager_bell.h"

/* she */
#define COMES_WITHIN_M 4.0f /* of where she would stand */
#define COMES_NEAR_M 0.5f
#define KEYS_WALK 0.75f
#define LAST_STEPS_MPS 0.8f
#define FOLLOWS_MPS 0.9f /* back and forth with the rope */
#define ARRIVES_M 0.09f
#define TURNED_RAD 0.2f
#define GIVES_UP_S 8.0f
#define HAULS_LEAN 0.55f
#define HAULS_SINK_M 0.07f
#define HAUL_FULL_M 0.7f
#define WRIST_BACK_M 0.07f
#define HANDS_APART_M 0.10f

/* the villager */
#define AT_ROPE_M 0.35f
#define HIS_HAUL_M 0.50f
#define HIS_REST_S 4.5f /* TASTE: with the rest a blow every ten seconds */
#define FIRST_REST_S 2.0f

/* what answers */
#define SLIDES_FROM 0.10f     /* of a full blow, and what lies on one side of the roof lets go; */
#define BOTH_SLIDE_FROM 0.45f /* on both */
#define LIES_AGAIN_M 0.08f    /* of new snow */
#define NIGHT_SUN_Z 0.01f /* the sun is on the horizon */

/* ---- she ---- */

static Vec2 to_her_place(const Sim *sim) {
    const Vec3 her = sim->world.ents[sim->hero_entity].pos;
    return vec2_sub(bell_stand_m(&sim->bell, sim->bell.beam_rad), (Vec2){ her.x, her.y });
}

static bool is_by_the_rope(const Sim *sim, Input *keys) {
    const HeroMotion her = sim_hero_motion(sim);
    const Vec2 left_m = to_her_place(sim);
    if (vec2_len(left_m) > COMES_NEAR_M) {
        keys->move = vec2_scale(vec2_norm(left_m), KEYS_WALK);
        keys->aim = vec2_norm(left_m);
        return false;
    }
    return vec2_len(left_m) < ARRIVES_M &&
           fabsf(remainderf(her.heading_rad - sim->hero.facing_rad, TAU_F)) < TURNED_RAD;
}

Input sim_bell_input(Sim *sim, const Input *in) {
    BellRinger *she = &sim->bell_hers;
    if (!sim->bell.is_there || sim->hero_entity == SIM_NO_HERO) {
        return *in;
    }
    if (she->does == BELL_LEFT_ALONE) {
        if (!in->pressed[ACT_INTERACT] || sim->bell_his.does != BELL_LEFT_ALONE ||
            !sim_hands_are_free(sim) || vec2_len(to_her_place(sim)) > COMES_WITHIN_M) {
            return *in;
        }
        *she = (BellRinger){ .does = BELL_GONE_TO };
    }
    const bool may_leave = she->does != BELL_HAULED;
    if ((may_leave && vec2_len(in->move) > 0) || (she->does == BELL_GONE_TO && she->s > GIVES_UP_S)) {
        she->does = BELL_LEFT_ALONE;
        return *in;
    }
    she->wants = in->held[ACT_INTERACT];
    Input keys = input_neutral();
    const bool is_there = is_by_the_rope(sim, &keys);
    if (she->does == BELL_GONE_TO && is_there) {
        she->does = BELL_HAULED;
        she->s = 0;
    }
    if (vec2_len(keys.move) == 0) {
        const Vec2 left_m = to_her_place(sim);
        const float mps = she->does == BELL_GONE_TO ? LAST_STEPS_MPS : FOLLOWS_MPS;
        sim->hero.facing_rad = atan2f(-sim->bell.out.y, -sim->bell.out.x);
        if (vec2_len(left_m) > 0.5f * ARRIVES_M && she->does != BELL_LET_GO) {
            hero_take_step(&sim->hero, left_m, mps);
        }
    }
    return keys;
}

static float haul_share(const Sim *sim) {
    const float out_m = bell_beam_m(sim->bell.beam_rad);
    return clampf(out_m / HAUL_FULL_M, 0, 1);
}

void sim_bell_lean(const Sim *sim, HeroStance *stance) {
    const float share = sim->bell_hers.grips * haul_share(sim);
    stance->lean -= HAULS_LEAN * share;
    stance->sink_m += HAULS_SINK_M * share;
}

float sim_bell_arms(Sim *sim) {
    const float grips = sim->bell_hers.grips;
    if (grips <= 0) {
        return 0;
    }
    Skeleton *body = &sim->gait.body;
    const Vec3 rope = bell_rope_end(&sim->bell, sim->bell.beam_rad, grips);
    const Vec3 fingers = { -sim->bell.out.x, -sim->bell.out.y, 0 };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const float turn = side_sign(side);
        Vec3 wrist = vec3_sub(rope, vec3_scale(fingers, WRIST_BACK_M));
        wrist.z += side == SIDE_LEFT ? HANDS_APART_M : 0;
        const ArmGoal goal = {
            .wrist = wrist,
            .fingers = fingers,
            .pole = body_axes_vector(&body->chest, (Vec3){ -0.4f, 0.6f * turn, -0.7f }),
            .share = smoothf(0, 1, grips),
            .palm = body_axes_vector(&body->chest, (Vec3){ 0, -turn, 0 }),
            .cups = 1,
            .shuts = 1,
        };
        skeleton_reach(body, side, &goal);
    }
    return grips;
}

/* ---- the villager of the last night ---- */

/* -1: nobody stands at the rope for that */
static int32_t find_ringer(const Sim *sim) {
    const int32_t rope = village_spot_of(&sim->ways, SPOT_BELL, -1, 0);
    for (int32_t i = 0; i < sim->villagers.count && rope >= 0; i++) {
        const Villager *v = &sim->villagers.all[i];
        const Vec2 off = vec2_sub((Vec2){ v->body.pos.x, v->body.pos.y }, sim->ways.spot[rope].at_m);
        if (!v->sleeps && v->day.stage == DAY_THERE && v->day.duty == DUTY_BELL &&
            v->does == VILLAGER_STANDS && vec2_len(off) < AT_ROPE_M) {
            return i;
        }
    }
    return -1;
}

static bool is_near_midnight(const Sim *sim) {
    const float hour = clock_hour(&sim->clock);
    return hour < 12 || hour >= 23.75f;
}

static BellPull step_his(Sim *sim, int32_t ringer) {
    BellRinger *he = &sim->bell_his;
    if (ringer < 0) {
        *he = (BellRinger){ 0 };
        sim->bell_rests_s = FIRST_REST_S;
        return (BellPull){ 0 };
    }
    if (he->does == BELL_LEFT_ALONE && is_near_midnight(sim) &&
        sim->bell.night_blows < BELL_NIGHT_BLOWS && sim->bell_hers.does == BELL_LEFT_ALONE) {
        sim->bell_rests_s -= SIM_DT_S;
        if (sim->bell_rests_s <= 0) {
            sim->bell_rests_s = HIS_REST_S;
            *he = (BellRinger){ .does = BELL_HAULED };
        }
    }
    const bool hauls = he->does == BELL_HAULED && bell_beam_m(sim->bell.beam_rad) < HIS_HAUL_M;
    const BellPull pull = bell_ringer_step(he, &sim->bell, hauls, SIM_DT_S);
    sim->villagers.all[ringer].day.hauls = he->grips * haul_share(sim);
    return pull;
}

void sim_bell_folk_arms(Sim *sim) {
    const int32_t ringer = sim->bell_his.grips > 0 ? find_ringer(sim) : -1;
    if (ringer >= 0) {
        const float grips = sim->bell_his.grips;
        villager_hold_rope(&sim->villagers.all[ringer],
                           bell_rope_end(&sim->bell, sim->bell.beam_rad, grips), grips,
                           atan2f(-sim->bell.out.y, -sim->bell.out.x));
    }
}

/* ---- what answers ---- */

static void shake_roof(Sim *sim) {
    TempleBell *bell = &sim->bell;
    if (!snow_lies(&sim->snow)) {
        return;
    }
    const bool lies_again = sim->snow.filled_m - bell->snow_filled_m > (double)LIES_AGAIN_M;
    for (int32_t side = 0; side < 2; side++) {
        const float from = side == 0 ? SLIDES_FROM : BOTH_SLIDE_FROM;
        const RoofLotPlace slope = bell_roof_lot(bell, side);
        if ((bell->snow_gone[side] == 0 || lies_again) && bell->ring.hard > from &&
            snow_roofs_throw(&sim->snow_roofs, &sim->snow, &slope, side)) {
            bell->snow_gone[side] = 1;
            bell->snow_filled_m = sim->snow.filled_m;
        }
    }
}

/* The gust of shock.h runs at its own pace and dies soon: told so that its front is where the ring
 * is, and as hard as that. */
static void push_air(Sim *sim) {
    const BellRing *ring = &sim->bell.ring;
    Shock *push = &sim->bell.push;
    const bool was_on = push->is_on;
    const float out_m = BELL_RING_MPS * ring->age_s, age_s = out_m / SHOCK_MPS;
    *push = (Shock){ .is_on = ring->is_on,
                     .at = ring->at,
                     .age_s = age_s,
                     .hard = bell_ring_left(ring, out_m) * expf(age_s / SHOCK_FADES_S) };
    if (push->is_on) {
        grass_feel_shock(&sim->grass, push, SIM_DT_S);
    }
    if (push->is_on || was_on) {
        sim->shock = sim->outfit.shock = push->is_on ? *push : (Shock){ 0 };
    }
}

static void tell_who_hears(Sim *sim, int32_t ringer) {
    TempleBell *bell = &sim->bell;
    const float far_m = SOUND_SPEED_MPS * bell->ring.age_s;
    const float was_m = far_m - SOUND_SPEED_MPS * SIM_DT_S;
    villagers_hear_bell(&sim->villagers, bell->ring.at, was_m, far_m,
                        sim->sky.sun_dir.z < NIGHT_SUN_Z, ringer);
    deer_hear_bell(&sim->deer, (Vec2){ bell->ring.at.x, bell->ring.at.y }, was_m, far_m);
}

void sim_bell_step(Sim *sim) {
    TempleBell *bell = &sim->bell;
    if (!bell->is_there) {
        return;
    }
    BellPull pull = bell_ringer_step(&sim->bell_hers, bell, sim->bell_hers.wants, SIM_DT_S);
    const int32_t ringer = find_ringer(sim);
    const BellPull his = step_his(sim, ringer);
    pull = his.most_n > 0 ? his : pull;
    const uint32_t struck = bell->struck;
    bell_step(bell, &pull, SIM_DT_S);
    if (!villager_rings_now(clock_calendar_day(&sim->clock))) {
        bell->night_blows = 0;
    }
    if (bell->struck != struck) {
        bell->night_blows += ringer >= 0;
        shake_roof(sim);
    }
    push_air(sim);
    if (bell->ring.is_on) {
        tell_who_hears(sim, ringer);
    }
}
