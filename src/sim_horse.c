#include "sim_horse.h"

#include "footing.h"
#include "hero_sword_hold.h"

#define KEYS_WALK 0.75f /* of her walk, on her way to its side */
#define COMES_NEAR_M 0.5f
#define ARRIVES_M 0.06f
#define LAST_STEPS_MPS 0.7f
#define TURNED_RAD 0.18f
#define GIVES_UP_S 9.0f
#define ROUND_AHEAD_M 1.55f /* round its head she keeps this far from its middle */
#define ROUND_ASIDE_M 0.85f
#define FEET_UP_M 0.70f /* in the stirrups */
#define HARDEST_MPS 9.0f
#define DRY_BELOW 0.3f /* wetness of soil that still throws up dust */
#define SPLASH_HARD 0.95f

#define LEFT_BEHIND_M 70.0f

static Input go_to_its_side(Sim *sim);
static void whistle(Sim *sim, Vec2 her);

Input sim_ride_input(Sim *sim, const Input *in) {
    Ride *ride = &sim->ride;
    Horse *horse = &sim->horse;
    if (sim->hero_entity == SIM_NO_HERO) {
        return *in;
    }
    const Entity *her = &sim->world.ents[sim->hero_entity];
    if (in->pressed[ACT_WHISTLE] && !ride_carries(ride)) {
        ride->whistles++;
        whistle(sim, (Vec2){ her->pos.x, her->pos.y });
    }
    if (!horse->is_there) {
        return *in;
    }
    if (ride_carries(ride)) {
        return ride_steer(ride, horse, in, SIM_DT_S);
    }
    if (ride->state == RIDE_GOES) {
        if (vec2_len(in->move) > 0 || (ride->goes_s += SIM_DT_S) > GIVES_UP_S) {
            ride->state = RIDE_NOT; /* the keys take her away again */
            return *in;
        }
        return go_to_its_side(sim);
    }
    const bool may = in->pressed[ACT_INTERACT] && her->grounded && sim->sword.move == MOVE_SHEATHED;
    if (may && ride_begin(ride, horse, her)) {
        Input none = input_neutral();
        none.aim = in->aim;
        return none;
    }
    return *in;
}

/* Her horse hears her anywhere on the island. The first time, or when she has left it far behind,
 * it comes from a place that she cannot see: it has followed her. */
static void whistle(Sim *sim, Vec2 her) {
    Horse *horse = &sim->horse;
    const MappedLand land = sim_land(sim);
    const bool is_away =
        !horse->is_there || vec2_len(vec2_sub(horse_at(horse), her)) > LEFT_BEHIND_M;
    const bool has_map = land.biomes->biome;
    HorseWay way = { 0 };
    const bool gets_here = has_map && horse->is_there &&
                           horse_way_find(&way, land, &sim->colliders, horse_at(horse), her);
    if (has_map && !gets_here && is_away &&
        horse_way_from_afar(&way, land, &sim->colliders, her, sim->hero.facing_rad)) {
        const Vec2 along = vec2_sub(way.point[1], way.point[0]);
        horse_settle(horse, &sim->bodies, land, way.point[0], atan2f(along.y, along.x));
        horse->trust = 1;
    }
    horse_whistled(horse, her);
    horse->way = way;
}

/* From its right side she goes round its head: nobody walks past behind a horse. */
static Input go_to_its_side(Sim *sim) {
    Horse *horse = &sim->horse;
    const HeroMotion her = sim_hero_motion(sim);
    const Vec2 at = { her.pos.x, her.pos.y };
    const Vec2 off = vec2_rot(vec2_sub(at, horse_at(horse)), -horse->walker.heading_rad);
    Vec2 to = ride_beside(horse);
    if (off.y < 0.3f) {
        const float aside_m = off.x < ROUND_AHEAD_M - 0.3f ? copysignf(ROUND_ASIDE_M, off.y) : ROUND_ASIDE_M;
        to = vec2_add(horse_at(horse), vec2_rot((Vec2){ ROUND_AHEAD_M, aside_m }, horse->walker.heading_rad));
    }
    const Vec2 left_m = vec2_sub(to, at);
    Input keys = input_neutral();
    if (off.y < 0.3f || vec2_len(left_m) > COMES_NEAR_M) {
        keys.move = keys.aim = vec2_norm(left_m);
        keys.move = vec2_scale(keys.move, KEYS_WALK);
        return keys;
    }
    sim->hero.facing_rad = ride_faces_rad(horse);
    if (vec2_len(left_m) > ARRIVES_M) {
        hero_take_step(&sim->hero, left_m, LAST_STEPS_MPS);
        return keys;
    }
    const float turned = remainderf(her.heading_rad - ride_faces_rad(horse), TAU_F);
    if (fabsf(turned) < TURNED_RAD && vec2_len((Vec2){ her.vel.x, her.vel.y }) < HERO_STILL_MPS &&
        horse->walker.speed_mps < HERO_STILL_MPS) {
        sim->ride.state = RIDE_MOUNTS;
        sim->ride.climbs_s = 0;
    }
    return keys;
}

void sim_horse_step(Sim *sim) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const Vec2 at = horse_at(&sim->horse);
    horse_step(&sim->horse, &sim->bodies,
               &(HorseSurroundings){ .land = sim_land(sim),
                                     .colliders = &sim->colliders,
                                     .fire = &sim->grass_fire,
                                     .her = has_her ? &sim->world.ents[sim->hero_entity] : NULL,
                                     .she_cuts = has_her && hero_sword_in_cut(&sim->sword) &&
                                                 !ride_carries(&sim->ride),
                                     .wind_mps = vec2_scale(wind_at_ref(&sim->wind, at.x, at.y), 0.6f),
                                     .dt_s = SIM_DT_S });
}

void sim_ride_carry(Sim *sim) {
    Ride *ride = &sim->ride;
    Horse *horse = &sim->horse;
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *her = &sim->world.ents[sim->hero_entity];
    if (!ride_carries(ride)) {
        horse_keep_out(horse, her);
        return;
    }
    const Vec2 beside = ride_beside(horse);
    const Vec3 on_ground = { beside.x, beside.y, terrain_height(&sim->terrain, beside.x, beside.y) };
    const Vec3 in_saddle = vec3_add(horse->body.pos, (Vec3){ 0, 0, FEET_UP_M });
    her->pos = vec3_lerp(on_ground, in_saddle, smoothf(1.0f, 2.3f, ride->climbs_s));
    her->vel = horse->body.vel;
    her->grounded = true;
    if (ride->climbs_s > 1) {
        sim->hero.facing_rad = sim->hero.heading_rad = horse->walker.heading_rad;
    } else {
        sim->hero.facing_rad = sim->hero.heading_rad = ride_faces_rad(horse);
    }
}

void sim_ride_body(Sim *sim) {
    Ride *ride = &sim->ride;
    Horse *horse = &sim->horse;
    if (!ride_carries(ride) || !ride_step(ride, horse, &sim->gait.body, SIM_DT_S)) {
        return;
    }
    ride->cuts = hero_sword_in_cut(&sim->sword);
    const SwordMoveId move = sim->sword.move;
    if (ride->cuts && move != MOVE_DRAW && move != MOVE_SADDLE_CUT) { /* they go through it */
        hero_sword_begin(&sim->sword, MOVE_SADDLE_CUT, 0);
    }
    ride_pose(ride, horse, &sim->gait.stance, &sim->gait, SIM_DT_S);
    sim->sword.left_busy = ride_holds(ride);
    if (ride->state == RIDE_SITS) {
        const Vec3 *joint = sim->gait.body.joint;
        for (int32_t i = 0; i < 2; i++) { /* with the sword in her right hand the left one has both */
            const int32_t side = move == MOVE_SHEATHED ? i : SIDE_LEFT;
            horse->reins[i] = vec3_lerp(joint[JOINT_WRIST + side], joint[JOINT_HAND + side], 0.55f);
        }
    }
}

static HorseTrack track_of(const Sim *sim, const HorseHoof *hoof) {
    const Horse *horse = &sim->horse;
    const Footing ground = footing_of_ground(sim, NULL, hoof->at);
    const bool on_thing =
        hoof->at.z > terrain_height(&sim->terrain, hoof->at.x, hoof->at.y) + 0.03f;
    return (HorseTrack){ .at = hoof->at,
                         .heading_rad = horse->walker.heading_rad,
                         .hard = clampf(horse->walker.speed_mps / HARDEST_MPS, 0.05f, 1),
                         .grass_m = on_thing ? 0 : ground.grass_m,
                         .step = sim->clock.step,
                         .ground = (uint8_t)(on_thing ? FOOTING_WOOD : ground.kind),
                         .is_dry = puddles_wetness_at(&sim->puddles, (Vec2){ hoof->at.x, hoof->at.y }) <
                                   DRY_BELOW };
}

void sim_horse_treads(Sim *sim) {
    Horse *horse = &sim->horse;
    HorseTracks *tracks = &sim->tracks;
    for (int32_t i = 0; i < HOOF_COUNT && horse->is_there; i++) {
        const HorseHoof *hoof = &horse->gait.hoof[i];
        const bool lands = hoof->planted && !horse->was_down[i];
        horse->was_down[i] = hoof->planted;
        if (!lands) {
            continue;
        }
        const HorseTrack track = track_of(sim, hoof);
        tracks->all[tracks->count++ % HORSE_TRACKS_MAX] = track;
        const Vec2 at = { hoof->at.x, hoof->at.y };
        if (track.ground == FOOTING_WATER) {
            hero_swim_mark(&sim->swim, SWIM_STEP, at, 0.15f + SPLASH_HARD * track.hard);
            sim->swim.marks[(sim->swim.marked - 1) % SWIM_MARKS].at.z = /* there, not where she is */
                biomes_water_level_m(&sim->biomes, &sim->terrain, at);
        } else if (track.ground == FOOTING_SNOW) {
            snow_tread_hoof(&sim->snow, &sim->terrain, at, track.heading_rad);
        }
    }
}

uint32_t sim_horse_hash(const Sim *sim, uint32_t hash) {
    return ride_hash(horse_hash(hash, &sim->horse), &sim->ride);
}
