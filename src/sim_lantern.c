#include "sim_lantern.h"

#define EDGE_DEPTH_M 0.10f /* there it floats */
#define EDGE_LOOKS 16
#define EDGE_STEP_M 0.1f
#define EDGE_REACH_M 1.8f
#define GOES_MPS 0.8f
#define ARRIVES_M 0.06f
#define GIVES_UP_S 3.0f
#define TURNED_RAD 0.10f
#define HANDS_OUT 0.6f /* of their way: it is in them from then on */
#define LIGHTS_S 1.0f  /* she holds it so long before it burns ... */
#define LOWERS_S 2.7f  /* ... and before it goes down */
#define OVER_PALMS_M 0.02f
#define UNDER_RAFT_M 0.012f /* her hands sink away from it */
#define PUSH_MPS 0.22f
#define LOOKS_AFTER_S 1.4f

static bool kneels_down(Sim *sim);
static void go_there(Sim *sim);

Input sim_lantern_input(Sim *sim, const Input *in) {
    LanternHand *hand = &sim->lantern_hand;
    HeroKneel *kneel = &sim->kneel;
    if (sim->hero_entity == SIM_NO_HERO ||
        (!hand->is_on && !(in->pressed[ACT_INTERACT] && kneels_down(sim)))) {
        return *in;
    }
    const bool leaves = vec2_len(in->move) > 0;
    sim->kneel_wish = (KneelWish){ 0 };
    if (kneel->state == KNEEL_GOES) {
        if (leaves) {
            *kneel = (HeroKneel){ 0 };
            hand->is_on = false;
            return *in;
        }
        go_there(sim);
    } else if (kneel->state == KNEEL_DOWN && kneel->down >= 1) {
        hand->time_s += SIM_DT_S;
        const bool holds = !hand->has_let_go;
        sim->kneel_wish.holds = holds;
        sim->kneel_wish.sinks = holds && hand->time_s > LOWERS_S;
        if (!holds && (hand->time_s > LOOKS_AFTER_S || leaves)) {
            hero_kneel_rise(kneel);
        }
    } else if (kneel->state == KNEEL_RISES && kneel->down <= 0) {
        *kneel = (HeroKneel){ 0 };
        sim->sit.hands_left = 0;
        hand->is_on = false;
    }
    Input still = input_neutral();
    still.aim = in->aim;
    return still;
}

/* The nearest place where the river is deep enough, and she before it. False where there is none
 * or she has something else in her hands. */
static bool kneels_down(Sim *sim) {
    const Entity *her = &sim->world.ents[sim->hero_entity];
    const Vec2 at = { her->pos.x, her->pos.y };
    const Terrain *t = &sim->terrain;
    if (!her->grounded || sim->sword.move != MOVE_SHEATHED || !sim->terrain.catchment ||
        sim->kneel.state != KNEEL_NOT || sim->sky.sun_dir.z > 0) { /* by day nobody would see it */
        return false;
    }
    for (float far_m = 0; far_m < EDGE_REACH_M; far_m += EDGE_STEP_M) {
        for (int32_t i = 0; i < EDGE_LOOKS; i++) {
            const float turn = TAU_F * (float)i / EDGE_LOOKS;
            const Vec2 way = { cosf(turn), sinf(turn) };
            const Vec2 edge = vec2_add(at, vec2_scale(way, far_m));
            float level_m;
            if (river_depth_m(t, edge, &level_m) < EDGE_DEPTH_M || level_m <= t->sea_level_m) {
                continue;
            }
            const TerrainSample bank = terrain_sample(t, edge.x, edge.y);
            const Vec2 out = vec2_norm((Vec2){ -bank.slope_x, -bank.slope_y });
            const Vec2 spot = vec2_sub(edge, vec2_scale(out, KNEEL_TO_WATER_M));
            if (vec2_len(vec2_sub(spot, at)) > EDGE_REACH_M ||
                river_depth_m(t, spot, NULL) > EDGE_DEPTH_M) {
                continue;
            }
            hero_kneel_begin(&sim->kneel, spot, atan2f(out.y, out.x), level_m);
            sim->lantern_hand = (LanternHand){ .is_on = true, .lantern = -1 };
            return true;
        }
    }
    return false;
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

/* it lies on both her palms until the water has it */
static void carry(Sim *sim) {
    LanternHand *hand = &sim->lantern_hand;
    const HeroKneel *kneel = &sim->kneel;
    if (hand->has_let_go || kneel->both < HANDS_OUT) {
        return;
    }
    Vec3 at = vec3_lerp(kneel->palm[SIDE_LEFT], kneel->palm[SIDE_RIGHT], 0.5f);
    at.z = fmaxf(at.z + OVER_PALMS_M, kneel->surface_m);
    if (hand->lantern < 0) {
        hand->lantern = river_lantern_make(&sim->lanterns, at, kneel->faces_rad);
    }
    RiverLantern *lantern = &sim->lanterns.all[hand->lantern];
    lantern->prev = lantern->at;
    lantern->at = at;
    if (hand->time_s > LIGHTS_S && !hand->has_lit) {
        hand->has_lit = true;
        river_lantern_kindle(lantern);
    }
    const float palms_m = fmaxf(kneel->palm[SIDE_LEFT].z, kneel->palm[SIDE_RIGHT].z);
    if (palms_m < kneel->surface_m - UNDER_RAFT_M) {
        river_lantern_let_go(lantern, vec2_rot((Vec2){ PUSH_MPS, 0 }, kneel->faces_rad));
        hand->has_let_go = true;
        hand->time_s = 0;
    }
}

void sim_lantern_body(Sim *sim) {
    if (sim->lantern_hand.is_on && sim->kneel.state >= KNEEL_DOWN) {
        hero_kneel_step(&sim->kneel, &sim->kneel_wish, SIM_DT_S);
        hero_kneel_pose(&sim->kneel, &sim->gait, &sim->sit, SIM_DT_S);
        carry(sim);
    }
}

void sim_lanterns_step(Sim *sim) {
    const HeroMotion her = sim_hero_motion(sim);
    const LanternAround around = {
        &sim->terrain,   &sim->colliders,         &sim->wind, &sim->rain, &sim->bodies,
        sim_time_s(sim), { her.pos.x, her.pos.y }
    };
    river_lanterns_step(&sim->lanterns, &around, SIM_DT_S);
}
