#include "sim_hero.h"

#include <stdlib.h>

#include "grass_shock.h"
#include "grass_trail.h"
#include "hero_distance.h"
#include "hero_swim_pose.h"
#include "physics_constants.h"
#include "river_flow.h"
#include "sim_bell.h"
#include "sim_boat.h"
#include "sim_fireworks.h"
#include "sim_grass.h"
#include "sim_rope_bridge.h"
#include "sim_lantern.h"
#include "sim_koi.h"
#include "sim_whet.h"
#include "sim_house.h"
#include "sim_horse.h"
#include "sim_snow.h"

#define BOWS_SINK_M 0.11f /* TASTE: under a load as heavy as she is */
#define BOWS_LEAN 0.16f
#define HER_BOW_RAD 0.7f /* 40 degrees: to those she respects */
#define SNOW_FELT_S 0.15f /* she lifts her feet to a new depth in about this time */
#define LEG_AHEAD_S 0.5f /* a step of hers: so far ahead she has not trodden yet */
#define SILK_TAKES_UP 1.5f    /* times its own mass of water, dripping wet */
#define SPLASHES_FROM_M 0.06f /* water this deep and deeper */
#define WADE_LEAN 0.16f       /* TASTE: into water up to her breast, as she goes */
#define FALL_CARRIES_MPS 0.7f /* what comes down has to run away under her: assumed */
#define WAKES_UNDER_M 0.05f
#define FLASH_SINK_M 0.15f
#define FLASH_LEAN 0.35f

static float grass_before(const Grass *grass, const Entity *hero);
static float load_on(const FallWater *water, const Entity *hero);
static void bow_under(HeroStance *stance, float load_n);
static void lift_feet_from_snow(Sim *sim, const Entity *hero);
static void shock_goes_on(Sim *sim);
static HerParts parts_of_her(Sim *sim);
static void duel_goes_on(Sim *sim);
static void exchange_goes_on(Sim *sim);
static void fight_moved_her(Sim *sim, Vec3 feet, float cloth_s);
static void stand_gait_still(Sim *sim);
static void feet_splash(Sim *sim, const bool *stood);

void sim_set_hero(Sim *sim, int32_t entity) {
    bool is_entity = entity >= 0 && entity < sim->world.nents;
    sim->hero_entity = is_entity ? entity : SIM_NO_HERO;
    if (sim->hero_body != BODY_NONE) {
        bodies_remove(&sim->bodies, sim->hero_body);
    }
    sim->hero_body = is_entity ? hero_body_add(&sim->bodies, &sim->world.ents[entity], HERO_MASS_KG) : BODY_NONE;
    stand_gait_still(sim);
}

void sim_learn_moves(Sim *sim) {
    hero_walk_forget(sim->walk);
    hero_walk_forget(sim->folk_walk);
    sim->walk = hero_walk_learn(&HER_MANNER);
    sim->folk_walk = sim->walk ? hero_walk_learn(&FOLK_MANNER) : NULL;
    sim->gait.walk = sim->walk;
    hero_sword_forget(sim->lessons);
    sim->lessons = hero_sword_learn();
    sim->sword.moves = sim->lessons ? sim->lessons->move : NULL;
}

void sim_begin_duel(Sim *sim, uint32_t seed, Vec2 place, Vec2 way) {
    sim_place_hero(sim, place);
    duel_begin(&sim->duel, &sim->terrain, seed, place, way);
}

void sim_begin_exchange(Sim *sim, Vec2 place, float way_rad) {
    sim_place_hero(sim, place);
    if (!exchange_begin(&sim->exchange, &sim->terrain, place, way_rad)) {
        return; /* exchange.h has said why */
    }
    exchange_goes_on(sim);
    skeleton_begin_step(&sim->gait.body);
    hero_cloth_dress(&sim->outfit, &sim->gait.body);
}

void sim_set_hero_pace(Sim *sim, HeroPace pace) {
    sim->hero.pace = pace;
}

void sim_place_hero(Sim *sim, Vec2 at_m) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    if (sim->hero_body != BODY_NONE) { /* what lies on her or against her stays behind */
        const Vec3 from = bodies_pos_at(&sim->bodies, sim->hero_body, 1);
        bodies_wake_near(&sim->bodies, (Vec2){ from.x, from.y },
                         sim->bodies.radius_m[sim->hero_body] + BODIES_TOUCH_M);
    }
    Vec3 feet = { at_m.x, at_m.y, terrain_height(&sim->terrain, at_m.x, at_m.y) };
    const Entity there = { .pos = feet };
    feet.z = fmaxf(feet.z, sim_water_round(sim, &there).level_m - SWIM_DRAFT_M);
    entity_place(&sim->world.ents[sim->hero_entity], feet);
    sim->world.ents[sim->hero_entity].grounded = true;
    hero_stand_still(&sim->hero);
    stand_gait_still(sim);
}

void sim_seat_hero(Sim *sim, Vec3 at, float heading_rad) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *her = &sim->world.ents[sim->hero_entity];
    entity_place(her, at);
    her->grounded = true;
    sim->hero.facing_rad = heading_rad;
    hero_stand_still(&sim->hero);
    stand_gait_still(sim);
    hero_sit_down(&sim->sit, at, heading_rad);
    hero_sit_step(&sim->sit, &sim->gait.body, &sim->thrown, 0);
    skeleton_begin_step(&sim->gait.body);
    hero_cloth_dress_seated(&sim->outfit, &sim->gait.body, at.z);
}

void sim_throw_katana(Sim *sim, float from_rad, float speed_mps, float flight_s) {
    if (sim->sit.sits) {
        const KatanaThrow how = hero_sit_throw_at(&sim->sit, from_rad, speed_mps, flight_s);
        katana_throw(&sim->thrown, &how);
    }
}

HeroMotion sim_hero_motion(const Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (HeroMotion){ 0 };
    }
    return hero_motion(&sim->hero, &sim->world.ents[sim->hero_entity]);
}

void sim_hero_apply_throw(Sim *sim, const Input *in) {
    if (sim->hero_entity != SIM_NO_HERO && in->released[ACT_THROW]) {
        StoneThrow how = { &sim->world.ents[sim->hero_entity], in->aim, in->throw_charge_s };
        stones_throw(&sim->stones, &how, &sim->bodies, &sim->colliders);
    }
}

Entity sim_hero_apply_input(Sim *sim, const Input *in, const SurfaceQuery *surface) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (Entity){ 0 };
    }
    Entity *hero = &sim->world.ents[sim->hero_entity];
    const bool wades = sim_stands_on_terrain(sim, hero);
    const Vec2 stands = { hero->pos.x, hero->pos.y };
    const float grass_m =
        wades ? grass_before(&sim->grass, hero) + sim_snow_as_grass_m(sim, stands) : 0;
    const Swordswoman she = { &sim->hero, &sim->sword, hero };
    const EntitySurroundings around = { &sim->terrain, &sim->colliders };
    Input hers = hero_keep_distance(&she, &around, in);
    if (hero_sword_move(&sim->sword, sim->sword.move)->hands_low_m > 0 &&
        hero_sword_in_cut(&sim->sword)) {
        hers.move = (Vec2){ 0, 0 }; /* so low down she can neither walk nor leap */
        hers.pressed[ACT_JUMP] = false;
        if (!sim->gait.foot[SIDE_LEFT].planted || !sim->gait.foot[SIDE_RIGHT].planted) {
            hero_sword_wait(&sim->sword, 0); /* the last step comes to its end first */
        }
    }
    hers.move = vec2_scale(hers.move, sim_rope_bridge_pace(sim));
    const HeroWater round = sim_water_round(sim, hero);
    /* where there is a map there is water to swim in; elsewhere she stops breast-deep, as ever */
    hero->wade_depth_m = sim->biomes.biome ? INFINITY : hero->wade_depth_m;
    const bool floats = hero_swim_begin(&sim->swim, &round, hero);
    const float ground_m = terrain_height(&sim->terrain, hero->pos.x, hero->pos.y);
    hero->sunk_m = hero_swim_sinks_m(&sim->swim, ground_m, hero->sunk_m, SIM_DT_S);
    if (floats) {
        hero_swim_control(&sim->swim, &sim->hero, hero, &hers, &sim->terrain, SIM_DT_S);
        return *hero;
    }
    hero_step_control(&sim->hero, hero, &hers,
                      &(HeroFooting){ &sim->terrain, surface, SIM_DT_S, grass_m, &sim->colliders,
                                      fmaxf(round.level_m - hero->pos.z, 0), round.load_n,
                                      round.flow_mps });
    return *hero;
}

/* only standing, and with the sword in its sheath */
void sim_hero_step_bow(Sim *sim, const Input *in) {
    const bool may = sim->hero_entity != SIM_NO_HERO && sim->sword.move == MOVE_SHEATHED &&
                     sim->gait.vigour < 0.1f && vec2_len(in->move) <= 0;
    if (may && in->pressed[ACT_BOW]) {
        hero_bow_begin(&sim->bow);
    }
    hero_bow_step(&sim->bow, may, SIM_DT_S);
}

void sim_hero_carry_body(Sim *sim) {
    if (sim->hero_body != BODY_NONE) {
        const HeroBody body = { &sim->bodies, sim->hero_body };
        hero_body_carry(body, &sim->world.ents[sim->hero_entity], SIM_DT_S);
    }
}

void sim_hero_end_step(Sim *sim, const Entity *before) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *hero = &sim->world.ents[sim->hero_entity];
    if (sim->hero_body != BODY_NONE) {
        const HeroSetOut from = { *before, { &sim->terrain, &sim->colliders }, SIM_DT_S };
        hero_body_feel((HeroBody){ &sim->bodies, sim->hero_body }, hero, &from);
    }
    hero_note_motion(&sim->hero, hero, SIM_DT_S);
}

/* eased, because under the eaves of a house the snow ends at a line */
static void lift_feet_from_snow(Sim *sim, const Entity *hero) {
    const Vec2 next = { hero->pos.x + LEG_AHEAD_S * hero->vel.x,
                        hero->pos.y + LEG_AHEAD_S * hero->vel.y };
    const float snow_m =
        snow_lies(&sim->snow) ? snow_depth_m(&sim->snow, &sim->terrain, next) : 0;
    sim->gait.snow_m += (snow_m - sim->gait.snow_m) * (1 - expf(-SIM_DT_S / SNOW_FELT_S));
}

void sim_hero_body_step(Sim *sim, const FallWater *water) {
    const SwordSurroundings near = { &sim->terrain, &sim->colliders, &sim->bodies,
                                     blade_edge_blunt(&sim->edge) };
    if (sim->duel.runs && sim->hero_entity != SIM_NO_HERO) {
        duel_goes_on(sim);
    } else if (sim->exchange.runs && sim->hero_entity != SIM_NO_HERO) {
        exchange_goes_on(sim);
    } else if (sim->hero_entity != SIM_NO_HERO) {
        const HeroMotion motion = sim_hero_motion(sim);
        sim->gait.stance = hero_sword_stance(&sim->sword);
        sim->gait.stance.bow_rad = hero_bow_rad(&sim->bow, HER_BOW_RAD);
        bow_under(&sim->gait.stance, load_on(water, &sim->world.ents[sim->hero_entity]));
        knocker_hand_stance(&sim->knocker_hand, &sim->gait.stance);
        sim_fireworks_stance(sim, &sim->gait.stance);
        sim->gait.stance.sink_m += FLASH_SINK_M * flash_crouch(&sim->flash);
        sim->gait.stance.lean += FLASH_LEAN * flash_crouch(&sim->flash);
        const Entity *hero = &sim->world.ents[sim->hero_entity];
        const float speed_mps = hypotf(hero->vel.x, hero->vel.y);
        const float wades = clampf(sim->swim.water.level_m - hero->pos.z, 0, 1);
        sim->gait.stance.lean += WADE_LEAN * wades * fminf(speed_mps, 1);
        const bool stood[SIDE_COUNT] = { sim->gait.foot[SIDE_LEFT].planted,
                                         sim->gait.foot[SIDE_RIGHT].planted };
        skim_pose_stance(&sim->skim.pose, sim->walk, &sim->gait.stance);
        archery_stance(&sim->archery, &sim->gait.stance);
        sim_house_lean(sim, &sim->gait.stance);
        sim_bell_lean(sim, &sim->gait.stance);
        lift_feet_from_snow(sim, hero);
        hero_shy_look(&sim->shy, &sim->gait);
        archery_look(&sim->archery, &sim->gait);
        hero_gait_step(&sim->gait, &motion, &(EntitySurroundings){ &sim->terrain, &sim->colliders },
                       SIM_DT_S);
        feet_splash(sim, stood);
        hero_swim_end(&sim->swim, hero, SIM_DT_S);
        if (hero_swim_has_water(&sim->swim) || sim->swim.share > 0) {
            hero_swim_pose(&sim->gait.body, &sim->swim, motion.heading_rad, hero->pos.z);
            hero_swim_float_cloth(&sim->swim, &sim->outfit, &sim->gait.body, SIM_DT_S);
        }
        sim_lantern_body(sim);
        sim_koi_body(sim);
        sim->sword.left_busy = hero_swim_takes_arms(&sim->swim, hero->pos.z);
        sim_ride_body(sim);
        sim_boat_body(sim);
        if (whetstone_runs(&sim->whetstone) && sim->whet_pose.kneel.state >= KNEEL_DOWN) {
            sim_whet_body_step(sim, &near);
        } else {
            hero_sword_hold(&sim->sword, &sim->gait.body, &near, SIM_DT_S);
        }
        blade_edge_wear(&sim->edge, &sim->sword, &sim->colliders);
        knocker_hand_reach(&sim->knocker_hand, &sim->knocker, &sim->gait.body);
        sim_fireworks_reach(sim);
        const float holds_rope = sim_bell_arms(sim);
        skim_pose_arms(&sim->skim.pose, sim->walk, &sim->gait.body, sim->skim.wanted.at);
        const float bows = fmaxf(fmaxf(hero_bow_hands(&sim->bow, &sim->gait.body), holds_rope),
                                 archery_arms(&sim->archery, &sim->gait.body));
        const bool is_free = sim->sword.left_busy == 0 && bows == 0;
        const float shies = is_free ? fmaxf(hero_shy_reach(&sim->shy, &sim->gait.body),
                                            sim_rope_bridge_reach(sim))
                                    : 0;
        sim->sword.left_busy = fmaxf(fmaxf(sim->sword.left_busy, shies),
                                     fmaxf(bows, skim_pose_left(&sim->skim.pose)));
        katana_step(&sim->thrown, SIM_DT_S);
        bandits_step(&sim->bandits, &sim->terrain, sim->wind.mean_mps, SIM_DT_S);
        sim_house_pose(sim);
        if (sim->sit.sits && !sim->seiza.is_on) {
            hero_sit_step(&sim->sit, &sim->gait.body, &sim->thrown, SIM_DT_S);
            shock_goes_on(sim);
        }
        sim->outfit.bed_lower_m = hero->sunk_m;
        sim->outfit.cloth.soaked =
            SILK_TAKES_UP * fmaxf(hero_swim_wetness(&sim->swim), sim->wetness.hers.soft);
        sim->outfit.astride = ride_carries(&sim->ride) ? ride_holds(&sim->ride) : 0;
        sim->outfit.tail_low = sim->swim.share > 0; /* no hair floats up through her hat */
        hero_cloth_step(&sim->outfit, &sim->gait.body, &sim->wind, &sim->terrain, SIM_DT_S);
    }
}

/* How high it stands where her legs go next, m: under her she has trodden it down already. On a
 * trail there is less of it. */
static float grass_before(const Grass *grass, const Entity *hero) {
    const Vec2 at = { hero->pos.x + LEG_AHEAD_S * hero->vel.x,
                      hero->pos.y + LEG_AHEAD_S * hero->vel.y };
    const GroundTaps taps = ground_taps(grass->grid, at);
    const float covered = ground_sample_u8(grass->cover, taps) * (1.0f / UINT8_MAX);
    const float lying = grass_lying_share((uint8_t)ground_sample_u8(grass->lying, taps));
    return ground_sample_u8(grass->length_cm, taps) * GRASS_M_PER_CM * covered * (1 - lying);
}

HeroWater sim_water_round(const Sim *sim, const Entity *hero) {
    const FallWater fall = sim_fall_water(sim), *water = &fall;
    const Vec2 at = { hero->pos.x, hero->pos.y };
    const float bed_m = terrain_height(&sim->terrain, at.x, at.y) -
                        river_pool_deeper_m(&sim->river_pool, &sim->terrain, at) -
                        river_pool_deeper_m(&sim->bridge_pool, &sim->terrain, at);
    HeroWater round = { -INFINITY, bed_m, { 0, 0 }, 0 };
    if (!sim->biomes.biome) {
        return round;
    }
    float level_m;
    const float fall_m = fall_depth_m(water, hero->pos);
    level_m = fall_m > 0 ? hero->pos.z + fall_m
                         : biomes_water_level_m(&sim->biomes, &sim->terrain, at);
    if (level_m < round.bed_m + WAKES_UNDER_M) {
        return round;
    }
    round.level_m = level_m;
    round.load_n = load_on(water, hero);
    if (round.load_n > 0) {
        const Vec2 way = sim->waterfall.way;
        round.flow_mps = vec2_scale(way, FALL_CARRIES_MPS);
    } else if (level_m > sim->terrain.sea_level_m && level_m != sim->biomes.pond_level_m) {
        round.flow_mps = river_flow_near(&sim->terrain, at);
    }
    return round;
}

static void feet_splash(Sim *sim, const bool *stood) {
    const float depth_m = sim->swim.water.level_m - sim->world.ents[sim->hero_entity].pos.z;
    for (int32_t side = 0; side < SIDE_COUNT && depth_m > SPLASHES_FROM_M; side++) {
        const Foot *foot = &sim->gait.foot[side];
        if (foot->planted && !stood[side] && !sim->swim.floats) {
            const Vec2 vel = { sim->hero.vel_mps.x, sim->hero.vel_mps.y };
            /* deep in it nothing leaves the surface any more */
            const float hard = fminf(0.15f + 0.25f * vec2_len(vel), 1) * expf(-depth_m);
            hero_swim_mark(&sim->swim, SWIM_STEP, (Vec2){ foot->sole.x, foot->sole.y }, hard);
        }
    }
}

static float load_on(const FallWater *water, const Entity *hero) {
    return fall_weight_n(water, hero->pos, hero->radius_m, hero->height_m);
}

/* knees and back give way under falling water, as under a load on the shoulders */
static void bow_under(HeroStance *stance, float load_n) {
    const float share = fminf(load_n / (HERO_MASS_KG * GRAVITY_MPS2), 1);
    stance->sink_m += BOWS_SINK_M * share;
    stance->lean += BOWS_LEAN * share;
}

/* it begins as the katana is stopped */
static void shock_goes_on(Sim *sim) {
    Shock *shock = &sim->shock;
    const float held_s = sim->sit.held_s;
    if (held_s >= 0 && held_s < SHOCK_LASTS_S) {
        *shock = (Shock){ true,
                          shock->is_on ? shock->at : katana_tip(&sim->thrown.pose),
                          { -sim->sit.to_thrower.x, -sim->sit.to_thrower.y },
                          held_s,
                          1,
                          { 0, 0 } };
        grass_feel_shock(&sim->grass, shock, SIM_DT_S);
    } else {
        *shock = (Shock){ 0 };
    }
    sim->outfit.shock = *shock;
}

static HerParts parts_of_her(Sim *sim) {
    return (HerParts){ &sim->gait.body, &sim->sword, &sim->sit, &sim->thrown, &sim->outfit };
}

static void duel_goes_on(Sim *sim) {
    const HerParts her = parts_of_her(sim);
    duel_step(&sim->duel, &sim->terrain, &her, &sim->bandits, SIM_DT_S);
    fight_moved_her(sim, duel_her_feet(&sim->duel, &sim->terrain),
                    duel_cloth_s(&sim->duel, SIM_DT_S));
}

static void exchange_goes_on(Sim *sim) {
    const HerParts her = parts_of_her(sim);
    exchange_step(&sim->exchange, &sim->terrain, &her, &sim->bandits, SIM_DT_S);
    const Vec3 hips = sim->gait.body.joint[JOINT_PELVIS];
    const Vec3 feet = { hips.x, hips.y, terrain_height(&sim->terrain, hips.x, hips.y) };
    fight_moved_her(sim, feet, SIM_DT_S);
}

/* The entity, which the camera and the world know, follows; then what hangs on her and on them. */
static void fight_moved_her(Sim *sim, Vec3 feet, float cloth_s) {
    Entity *hero = &sim->world.ents[sim->hero_entity];
    const Vec3 was = hero->pos;
    entity_place(hero, feet);
    hero->prev = was;
    hero->grounded = true;
    bandits_step(&sim->bandits, &sim->terrain, sim->wind.mean_mps, SIM_DT_S);
    hero_cloth_step(&sim->outfit, &sim->gait.body, &sim->wind, &sim->terrain, cloth_s);
}

static void stand_gait_still(Sim *sim) {
    sim->sit = (HeroSit){ 0 };
    sim->kneel = (HeroKneel){ 0 };
    sim->lantern_hand = (LanternHand){ 0 };
    sim->whetstone = (Whetstone){ 0 };
    sim->seiza = (HeroSeiza){ 0 };
    sim->thrown = (ThrownKatana){ 0 };
    hero_swim_reset(&sim->swim);
    if (sim->hero_entity == SIM_NO_HERO) {
        sim->gait = (HeroGait){ .walk = sim->gait.walk };
        sim->sword = (HeroSword){ .moves = sim->sword.moves };
        sim->bow = (HeroBow){ 0 };
        sim->outfit = (HeroCloth){ 0 };
        return;
    }
    const HeroMotion motion = sim_hero_motion(sim);
    hero_gait_stand(&sim->gait, &motion, &(EntitySurroundings){ &sim->terrain, &sim->colliders });
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    const HeroWater round = sim_water_round(sim, hero);
    if (hero->pos.z > round.bed_m && hero->pos.z < round.level_m) { /* put into the deep */
        sim->swim = (HeroSwim){ .water = round, .floats = true, .share = 1 };
        hero_swim_pose(&sim->gait.body, &sim->swim, motion.heading_rad, hero->pos.z);
        skeleton_begin_step(&sim->gait.body); /* and she was there before */
    }
    hero_sword_put_on(&sim->sword, &sim->gait.body);
    hero_cloth_dress(&sim->outfit, &sim->gait.body);
}
