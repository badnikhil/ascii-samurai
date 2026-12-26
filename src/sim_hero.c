#include "sim_hero.h"

#include <stdlib.h>

#include "grass_shock.h"
#include "grass_trail.h"
#include "hero_distance.h"
#include "physics_constants.h"
#include "sim_grass.h"
#include "sim_lantern.h"
#include "sim_koi.h"

#define BOWS_SINK_M 0.11f /* TASTE: under a load as heavy as she is */
#define BOWS_LEAN 0.16f
#define HER_BOW_RAD 0.7f /* 40 degrees: to those she respects */
#define LEG_AHEAD_S 0.5f /* a step of hers: so far ahead she has not trodden yet */

static float grass_before(const Grass *grass, const Entity *hero);
static float load_on(const FallWater *water, const Entity *hero);
static void bow_under(HeroStance *stance, float load_n);
static void shock_goes_on(Sim *sim);
static HerParts parts_of_her(Sim *sim);
static void duel_goes_on(Sim *sim);
static void exchange_goes_on(Sim *sim);
static void fight_moved_her(Sim *sim, Vec3 feet, float cloth_s);
static void stand_gait_still(Sim *sim);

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
    free(sim->walk);
    sim->walk = hero_walk_learn();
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
    const float grass_m = sim_stands_on_terrain(sim, hero) ? grass_before(&sim->grass, hero) : 0;
    const FallWater water = sim_fall_water(sim);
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
    hero_step_control(&sim->hero, hero, &hers,
                      &(HeroFooting){ &sim->terrain, surface, SIM_DT_S, grass_m, &sim->colliders,
                                      fall_depth_m(&water, hero->pos), load_on(&water, hero) });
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

void sim_hero_body_step(Sim *sim, const FallWater *water) {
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
        hero_gait_step(&sim->gait, &motion, &(EntitySurroundings){ &sim->terrain, &sim->colliders },
                       SIM_DT_S);
        sim_lantern_body(sim);
        sim_koi_body(sim);
        const SwordSurroundings near = { &sim->terrain, &sim->colliders, &sim->bodies };
        hero_sword_hold(&sim->sword, &sim->gait.body, &near, SIM_DT_S);
        knocker_hand_reach(&sim->knocker_hand, &sim->knocker, &sim->gait.body);
        katana_step(&sim->thrown, SIM_DT_S);
        bandits_step(&sim->bandits, &sim->terrain, sim->wind.mean_mps, SIM_DT_S);
        if (sim->sit.sits) {
            hero_sit_step(&sim->sit, &sim->gait.body, &sim->thrown, SIM_DT_S);
            shock_goes_on(sim);
        }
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
                          1 };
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
    sim->thrown = (ThrownKatana){ 0 };
    if (sim->hero_entity == SIM_NO_HERO) {
        sim->gait = (HeroGait){ .walk = sim->gait.walk };
        sim->sword = (HeroSword){ .moves = sim->sword.moves };
        sim->bow = (HeroBow){ 0 };
        sim->outfit = (HeroCloth){ 0 };
        return;
    }
    const HeroMotion motion = sim_hero_motion(sim);
    hero_gait_stand(&sim->gait, &motion, &(EntitySurroundings){ &sim->terrain, &sim->colliders });
    hero_sword_put_on(&sim->sword, &sim->gait.body);
    hero_cloth_dress(&sim->outfit, &sim->gait.body);
}
