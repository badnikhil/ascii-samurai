#include "sim_koi.h"

#define EDGE_REACH_M 1.3f /* she goes so far by herself to the place where she kneels */
#define GOES_MPS 0.8f
#define ARRIVES_M 0.05f
#define GIVES_UP_S 3.0f
#define TURNED_RAD 0.10f
#define SHORE_STEP_M 0.02f
#define ROCK_ROOM_M 0.45f
#define LURE_AHEAD_M 0.34f /* over the edge: there she can reach them */
#define KNOCKER_RING_STEPS 12
#define KNOCKER_RING_KG 0.05f
#define LURE_BEHIND_M 0.18f /* their noses go a little past her fingers, towards the edge */

static bool kneels_down(Sim *sim);
static void go_there(Sim *sim);

static bool is_kneeling(const Sim *sim) {
    return sim->kneel.state != KNEEL_NOT;
}

Input sim_koi_input(Sim *sim, const Input *in) {
    HeroKneel *kneel = &sim->kneel;
    if (sim->lantern_hand.is_on) { /* she kneels for that one: sim_lantern.c */
        return *in;
    }
    sim->kneel_wish = (KneelWish){ 0 };
    if (sim->hero_entity == SIM_NO_HERO || (!is_kneeling(sim) && !in->pressed[ACT_SIT])) {
        return *in;
    }
    if (!is_kneeling(sim) && !kneels_down(sim)) {
        return *in;
    }
    const bool holds = sim->koi_catch.hold == CATCH_IN_HAND;
    if (kneel->state == KNEEL_GOES) {
        const bool goes_on = vec2_len(in->move) == 0;
        kneel->state = goes_on ? KNEEL_GOES : KNEEL_NOT; /* the keys take her away again */
        if (!goes_on) {
            return *in;
        }
        go_there(sim);
    } else if (kneel->state == KNEEL_DOWN) {
        if (in->pressed[ACT_SIT] && kneel->down >= 1 && !holds) {
            hero_kneel_rise(kneel);
        }
        sim->kneel_wish = (KneelWish){ in->move, in->held[ACT_RUN], in->held[ACT_INTERACT], holds };
    } else if (kneel->down <= 0) {
        kneel->state = KNEEL_NOT;
        sim->sit.hands_left = 0;
    }
    Input still = input_neutral();
    still.aim = in->aim;
    return still;
}

/* False where there is no edge near, or she has something else to do. */
static bool kneels_down(Sim *sim) {
    const KoiPond *pond = &sim->koi.pond;
    const Entity *her = &sim->world.ents[sim->hero_entity];
    const Vec2 at = { her->pos.x, her->pos.y };
    if (pond->half_m.x <= 0 || !her->grounded || sim->sword.move != MOVE_SHEATHED ||
        koi_shore(pond, at) < 1) {
        return false;
    }
    const Vec2 edge = vec2_lerp(pond->middle_m, at, 1 / koi_shore(pond, at));
    const float here = koi_shore(pond, edge);
    const Vec2 out = vec2_norm(
        (Vec2){ koi_shore(pond, (Vec2){ edge.x + SHORE_STEP_M, edge.y }) - here,
                koi_shore(pond, (Vec2){ edge.x, edge.y + SHORE_STEP_M }) - here });
    const Vec2 spot = vec2_add(edge, vec2_scale(out, KNEEL_TO_WATER_M));
    bool is_free = vec2_len(vec2_sub(spot, at)) < EDGE_REACH_M;
    for (int32_t i = 0; i < KOI_ROCKS; i++) {
        const Vec3 rock = pond->rocks[i];
        is_free = is_free && (rock.z <= 0 || vec2_len(vec2_sub(spot, (Vec2){ rock.x, rock.y })) >
                                                 rock.z + ROCK_ROOM_M);
    }
    if (is_free) {
        hero_kneel_begin(&sim->kneel, spot, atan2f(-out.y, -out.x), pond->surface_m);
    }
    return is_free;
}

static void go_there(Sim *sim) {
    HeroKneel *kneel = &sim->kneel;
    const HeroMotion her = sim_hero_motion(sim);
    const Vec2 left_m = vec2_sub(kneel->spot, (Vec2){ her.pos.x, her.pos.y });
    kneel->goes_s += SIM_DT_S;
    sim->hero.facing_rad = kneel->faces_rad;
    if (vec2_len(left_m) > ARRIVES_M && kneel->goes_s < GIVES_UP_S) {
        hero_take_step(&sim->hero, left_m, GOES_MPS);
        return;
    }
    const float off_rad = remainderf(her.heading_rad - kneel->faces_rad, TAU_F);
    const bool stands = sim->gait.foot[SIDE_LEFT].planted && sim->gait.foot[SIDE_RIGHT].planted &&
                        vec2_len((Vec2){ her.vel.x, her.vel.y }) < HERO_STILL_MPS;
    if (stands && fabsf(off_rad) < TURNED_RAD) {
        kneel->spot = (Vec2){ her.pos.x, her.pos.y };
        kneel->floor_m = her.pos.z;
        kneel->state = KNEEL_DOWN;
    }
}

void sim_koi_body(Sim *sim) {
    HeroKneel *kneel = &sim->kneel;
    if (kneel->state >= KNEEL_DOWN && !sim->lantern_hand.is_on) {
        hero_kneel_step(kneel, &sim->kneel_wish, SIM_DT_S);
        hero_kneel_pose(kneel, &sim->gait, &sim->sit, SIM_DT_S);
    }
}

/* A pond is as warm as the days have been, not as the hour is. */
void sim_koi_step(Sim *sim) {
    const HeroMotion her = sim_hero_motion(sim);
    const HeroKneel *kneel = &sim->kneel;
    const Vec2 her_mps = { her.vel.x, her.vel.y };
    koi_catch_step(&sim->koi_catch, &sim->koi,
                   &(CatchAround){ kneel, &sim->gait, her_mps, &sim->sky, sim->kneel_wish.sinks },
                   SIM_DT_S);
    const bool in_water = kneel->palm[SIDE_RIGHT].z < kneel->surface_m;
    const Vec2 before_her = { KNEEL_TO_WATER_M + LURE_AHEAD_M, -0.10f };
    const Vec2 ahead = vec2_rot(before_her, kneel->faces_rad);
    const Vec2 behind = vec2_rot((Vec2){ LURE_BEHIND_M, 0 }, kneel->faces_rad);
    const Vec2 palm = { kneel->palm[SIDE_RIGHT].x, kneel->palm[SIDE_RIGHT].y };
    const KoiAround around = {
        .has_her = sim->hero_entity != SIM_NO_HERO,
        .her_m = { her.pos.x, her.pos.y },
        .her_mps = her_mps,
        .sky = &sim->sky,
        .bodies = &sim->bodies,
        .water_c = climate_on(sim->clock.day_of_year).temp_c + sim->atmosphere.warmer_c,
        .rain_mm_h = sim->rain.rate_mm_h,
        .has_lure = kneel->state == KNEEL_DOWN && kneel->down >= 1,
        .lure_m = vec2_sub(in_water ? palm : vec2_add(kneel->spot, ahead), behind),
    };
    koi_step(&sim->koi, &around, SIM_DT_S);
}

/* it feels her hand and her blade, and what it pours out makes rings on the pond */
void sim_knocker_step(Sim *sim) {
    const SwordSweep *blade = &sim->sword.sweep;
    const KnockerRod rod = { { blade->prev_base, blade->prev_tip }, { blade->base, blade->tip } };
    const bool is_drawn = sim->hero_entity != SIM_NO_HERO && sim->sword.move != MOVE_SHEATHED;
    const KnockerAround around = { sim->rain.rate_mm_h, is_drawn ? &rod : NULL,
                                   sim->knocker_hand.is_on, KNOCKER_HAND_AT_M };
    water_knocker_step(&sim->knocker, &around, SIM_DT_S);
    const float landed_kg = sim->knocker.landed_kg;
    if (landed_kg > 0 && sim->clock.step % KNOCKER_RING_STEPS == 0) {
        const Vec2 at = { sim->knocker.landed_at.x, sim->knocker.landed_at.y };
        koi_add_ring(&sim->koi, at, fminf(0.5f + landed_kg / KNOCKER_RING_KG, 1.6f));
    }
}
