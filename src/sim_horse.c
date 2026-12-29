#include "sim_horse.h"

#include "footing.h"
#include "hero_sword_hold.h"
#include "sim_grass_fire.h"
#include "sim_splash.h"

#define KEYS_WALK 0.75f /* of her walk, on her way to its side */
#define COMES_NEAR_M 0.5f
#define ARRIVES_M 0.06f
#define LAST_STEPS_MPS 0.7f
#define TURNED_RAD 0.18f
#define GIVES_UP_S 15.0f
#define GETS_ON_M 0.15f /* who goes no farther than this */
#define STAYS_S 1.0f    /* in so long is held up by something */
#define LED_ON_M 2.5f   /* the horse stops a metre before that */
#define ROUND_AHEAD_M 1.55f /* round its head she keeps this far from its middle */
#define ROUND_ASIDE_M 0.85f
#define FEET_UP_M 0.70f /* in the stirrups */
#define HARDEST_MPS 9.0f
#define DRY_BELOW 0.3f /* wetness of soil that still throws up dust */
#define HOOF_KG 1.5f /* with what moves of its leg: what throws up water */
#define HOOF_SPLASH_HALF_M 0.13f /* along its way: so the water flies to both sides */
#define LANDS_HARD_S 0.25f

#define LEFT_BEHIND_M 70.0f
/* A cut from the saddle: on her right, from behind her to before her */
#define SWING_REACH_M 1.25f
#define SWING_FROM_BEHIND_M 0.55f
#define SWING_UP_M 1.1f /* over the ground, at its lowest */
#define SWING_S 0.33f

static Input keys_in_the_saddle(Sim *sim, const Input *in);
static void choose_side(Sim *sim);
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
        return keys_in_the_saddle(sim, in);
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
        choose_side(sim);
        Input none = input_neutral();
        none.aim = in->aim;
        return none;
    }
    return *in;
}

/* What the bow wants of them goes on to sim_archery_decide. E beside a flame is for the arrow when it
 * goes no faster than a walk, else she gets down. */
static Input keys_in_the_saddle(Sim *sim, const Input *in) {
    Ride *ride = &sim->ride;
    const Archery *archery = &sim->archery;
    const bool can_shoot = archery->is_worn && ride_can_shoot(ride);
    const bool has_bow = can_shoot && archery->does != ARCHERY_AWAY;
    const bool kindles = has_bow && in->pressed[ACT_INTERACT] && sim_archery_is_by_flame(sim) &&
                         sim->horse.walker.speed_mps < HORSE_SPEEDS[HORSE_WALK].fastest_mps;
    Input reins = *in;
    reins.pressed[ACT_INTERACT] = in->pressed[ACT_INTERACT] && !kindles;
    ride->aims = has_bow && (archery_shoots(archery) || in->pressed[ACT_THROW]);
    Input left = ride_steer(ride, &sim->horse, &reins, SIM_DT_S);
    if (kindles) { /* it stands beside the flame */
        sim->horse.rein.pace = 0;
    }
    left.pressed[ACT_ARCHERY] = in->pressed[ACT_ARCHERY] && can_shoot;
    left.pressed[ACT_INTERACT] = kindles;
    left.pressed[ACT_THROW] = in->pressed[ACT_THROW] && has_bow;
    left.held[ACT_THROW] = in->held[ACT_THROW] && has_bow;
    left.released[ACT_THROW] = in->released[ACT_THROW] && has_bow;
    return left;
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

static HorseSurroundings round_the_horse(const Sim *sim) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    const Vec2 at = horse_at(&sim->horse);
    return (HorseSurroundings){ .land = sim_land(sim),
                                .colliders = &sim->colliders,
                                .flames = sim_flames(sim),
                                .her = has_her ? &sim->world.ents[sim->hero_entity] : NULL,
                                .she_cuts = has_her && hero_sword_in_cut(&sim->sword) &&
                                            !ride_carries(&sim->ride),
                                .wind_mps = vec2_scale(wind_at_ref(&sim->wind, at.x, at.y), 0.6f),
                                .dt_s = SIM_DT_S };
}

/* could she stand on that side of the horse? */
static bool has_room(const Sim *sim, bool on_right) {
    const Ride there = { .from_right = on_right };
    const Vec2 at = ride_beside(&there, &sim->horse);
    const Entity *her = &sim->world.ents[sim->hero_entity];
    const float ground_m = terrain_height(&sim->terrain, at.x, at.y);
    ColliderId near[8];
    const int32_t count = colliders_query_circle(&sim->colliders, at, her->radius_m, near, 8);
    for (int32_t i = 0; i < count; i++) {
        const Shape *shape = &colliders_get(&sim->colliders, near[i])->shape;
        if (shape->z1 > ground_m + HERO_STEP_M && shape->z0 < ground_m + her->height_m) {
            return false;
        }
    }
    return true;
}

static void choose_side(Sim *sim) {
    sim->ride.from_right = !has_room(sim, false) && has_room(sim, true);
    sim->ride.tried_both = false;
}

/* The horse takes a step or two away from what stands beside it, ahead or a little aside. */
static void lead_on(Sim *sim) {
    static const float ASIDE_RAD[] = { 0, 0.5f, -0.5f, 1.0f, -1.0f };
    Horse *horse = &sim->horse;
    const HorseSurroundings around = round_the_horse(sim);
    for (size_t i = 0; i < sizeof ASIDE_RAD / sizeof ASIDE_RAD[0]; i++) {
        const Vec2 on = vec2_rot((Vec2){ LED_ON_M, 0 }, horse->walker.heading_rad + ASIDE_RAD[i]);
        const Vec2 to = vec2_add(horse_at(horse), on);
        if (horse_can_go(horse, &around, to)) {
            horse_change_to(horse, HORSE_WANDERS);
            horse->goal_m = to;
            return;
        }
    }
    sim->ride.state = RIDE_NOT;
}

/* Something holds her up: round to the other side, or the horse has to move. */
static void try_another_way(Sim *sim) {
    Ride *ride = &sim->ride;
    ride->stays_s = 0;
    if (!ride->tried_both && has_room(sim, !ride->from_right)) {
        ride->from_right = !ride->from_right;
        ride->tried_both = true;
    } else {
        lead_on(sim);
    }
}

static bool is_held_up(Ride *ride, Vec2 at_m) {
    if (vec2_len(vec2_sub(at_m, ride->was_m)) > GETS_ON_M) {
        ride->was_m = at_m;
        ride->stays_s = 0;
    }
    ride->stays_s += SIM_DT_S;
    return ride->stays_s > STAYS_S;
}

/* From its other side she goes round its head: nobody walks past behind a horse. */
static Input go_to_its_side(Sim *sim) {
    Horse *horse = &sim->horse;
    Ride *ride = &sim->ride;
    if (horse->mood == HORSE_WANDERS) { /* she lets it go on, and looks for a free side then */
        ride->stays_s = 0;
        return input_neutral();
    }
    if (horse->mood == HORSE_GRAZES) { /* it is there */
        horse_change_to(horse, HORSE_WAITS);
        choose_side(sim);
    }
    const HeroMotion her = sim_hero_motion(sim);
    const Vec2 at = { her.pos.x, her.pos.y };
    const float side = ride_side(ride);
    Vec2 off = vec2_rot(vec2_sub(at, horse_at(horse)), -horse->walker.heading_rad);
    off.y *= side; /* above 0 she is on the side where she gets up */
    Vec2 to = ride_beside(ride, horse);
    if (off.y < 0.3f) {
        const float aside_m = off.x < ROUND_AHEAD_M - 0.3f ? copysignf(ROUND_ASIDE_M, off.y) : ROUND_ASIDE_M;
        to = vec2_add(horse_at(horse), vec2_rot((Vec2){ ROUND_AHEAD_M, side * aside_m }, horse->walker.heading_rad));
    }
    const Vec2 left_m = vec2_sub(to, at);
    Input keys = input_neutral();
    if (is_held_up(ride, at)) {
        try_another_way(sim);
        return keys;
    }
    if (off.y < 0.3f || vec2_len(left_m) > COMES_NEAR_M) {
        keys.move = keys.aim = vec2_norm(left_m);
        keys.move = vec2_scale(keys.move, KEYS_WALK);
        return keys;
    }
    sim->hero.facing_rad = ride_faces_rad(ride, horse);
    if (vec2_len(left_m) > ARRIVES_M) {
        hero_take_step(&sim->hero, left_m, LAST_STEPS_MPS);
        return keys;
    }
    const float turned = remainderf(her.heading_rad - ride_faces_rad(ride, horse), TAU_F);
    if (fabsf(turned) < TURNED_RAD && vec2_len((Vec2){ her.vel.x, her.vel.y }) < HERO_STILL_MPS &&
        horse->walker.speed_mps < HERO_STILL_MPS) {
        ride->state = RIDE_MOUNTS;
        ride->climbs_s = 0;
    }
    return keys;
}

void sim_horse_step(Sim *sim) {
    const HorseSurroundings around = round_the_horse(sim);
    horse_step(&sim->horse, &sim->bodies, &around);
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
    const Vec2 beside = ride_beside(ride, horse);
    const Vec3 on_ground = { beside.x, beside.y, terrain_height(&sim->terrain, beside.x, beside.y) };
    const Vec3 in_saddle = vec3_add(horse->body.pos, (Vec3){ 0, 0, FEET_UP_M });
    her->pos = vec3_lerp(on_ground, in_saddle, smoothf(1.0f, 2.3f, ride->climbs_s));
    her->vel = horse->body.vel;
    her->grounded = true;
    if (ride->climbs_s > 1) {
        sim->hero.facing_rad = sim->hero.heading_rad = horse->walker.heading_rad;
    } else {
        sim->hero.facing_rad = sim->hero.heading_rad = ride_faces_rad(ride, horse);
    }
}

/* Is there something in the way of the cut that her blade cannot go through, as a trunk or the pole
 * of a banner? Her blade or her arm would stop at it. */
static bool swing_is_barred(const Sim *sim) {
    const Horse *horse = &sim->horse;
    const Vec2 at = horse_at(horse);
    const float goes_m = SWING_S * horse->walker.speed_mps;
    ColliderId near[32];
    const int32_t count =
        colliders_query_circle(&sim->colliders, at, SWING_REACH_M + goes_m, near, 32);
    for (int32_t i = 0; i < count; i++) {
        const Collider *thing = colliders_get(&sim->colliders, near[i]);
        const Shape *shape = &thing->shape;
        /* bamboo, and wood that parts */
        const bool gives_way = surface_is_hollow(&thing->surface) && !thing->surface.is_trunk;
        if (gives_way || shape->z1 < horse->body.pos.z + SWING_UP_M) {
            continue;
        }
        const Vec2 off = vec2_rot(vec2_sub(shape->at, at), -horse->walker.heading_rad);
        const Vec2 on = vec2_rot((Vec2){ clampf(off.x, 0, goes_m), 0 }, horse->walker.heading_rad);
        if (off.y < 0 && off.x > -SWING_FROM_BEHIND_M &&
            shape_footprint_gap(shape, vec2_add(at, on)).gap_m < SWING_REACH_M) {
            return true;
        }
    }
    return false;
}

void sim_ride_body(Sim *sim) {
    Ride *ride = &sim->ride;
    Horse *horse = &sim->horse;
    if (ride->state == RIDE_SITS && ride->gets_down) {
        choose_side(sim); /* where she will land */
    }
    if (!ride_carries(ride) || !ride_step(ride, horse, &sim->gait.body, SIM_DT_S)) {
        return;
    }
    ride->cuts = hero_sword_in_cut(&sim->sword);
    const SwordMoveId move = sim->sword.move;
    if (ride->cuts && move != MOVE_DRAW && move != MOVE_SADDLE_CUT) { /* they go through it */
        hero_sword_begin(&sim->sword, MOVE_SADDLE_CUT, 0);
    }
    if (sim->sword.move == MOVE_SADDLE_CUT && swing_is_barred(sim)) { /* until she has ridden past */
        hero_sword_wait(&sim->sword, horse->walker.speed_mps);
    }
    const Archery *archery = &sim->archery;
    ride->shoots = archery->is_worn ? clampf(archery->pose.side.at, 0, 1) : 0;
    ride->shoots_rad = atan2f(archery->way.y, archery->way.x);
    ride_pose(ride, horse, &sim->gait.stance, &sim->gait, SIM_DT_S);
    sim->sword.left_busy = ride_holds(ride);
    if (ride->state == RIDE_SITS) {
        const Vec3 *joint = sim->gait.body.joint;
        const bool has_bow = archery->is_worn && archery->pose.left.at > 0.5f;
        /* while her right hand is at the string they lie on its neck */
        const float lets_go = has_bow ? clampf(archery->pose.right.at, 0, 1) : 0;
        for (int32_t i = 0; i < 2; i++) { /* the hand without sword or bow has both */
            const int32_t side = has_bow ? SIDE_RIGHT : move == MOVE_SHEATHED ? i : SIDE_LEFT;
            const Vec3 held = vec3_lerp(joint[JOINT_WRIST + side], joint[JOINT_HAND + side], 0.55f);
            horse->reins[i] = vec3_lerp(held, horse->reins[i], lets_go);
        }
    }
}

static HorseTrack track_of(const Sim *sim, const HorseHoof *hoof) {
    const Horse *horse = &sim->horse;
    const HorseJump *jump = &horse->jump;
    const bool has_leapt = jump->does == HORSE_JUMP_FLIES ||
                           (jump->does == HORSE_JUMP_LANDS && jump->since_s < LANDS_HARD_S);
    const Footing ground = footing_of_ground(sim, NULL, hoof->at);
    const bool on_thing =
        hoof->at.z > terrain_height(&sim->terrain, hoof->at.x, hoof->at.y) + 0.03f;
    return (HorseTrack){ .at = hoof->at,
                         .heading_rad = horse->walker.heading_rad,
                         .hard = has_leapt ? 1 : clampf(horse->walker.speed_mps / HARDEST_MPS, 0.05f, 1),
                         .grass_m = on_thing ? 0 : ground.grass_m,
                         .step = sim->clock.step,
                         .ground = (uint8_t)(on_thing ? FOOTING_WOOD : ground.kind),
                         .is_dry = puddles_wetness_at(&sim->puddles, (Vec2){ hoof->at.x, hoof->at.y }) <
                                   DRY_BELOW };
}

void sim_horse_treads(Sim *sim) {
    Horse *horse = &sim->horse;
    HorseTracks *tracks = &sim->tracks;
    snow_on_horse(&sim->snow, horse->walker.speed_mps, &sim->clock);
    for (int32_t i = 0; i < HOOF_COUNT && horse->is_there; i++) {
        const HorseHoof *hoof = &horse->gait.hoof[i];
        const bool lands = hoof->planted && !horse->was_down[i];
        /* as it leaves the ground its hind legs push once more, where they stood */
        const bool pushes_off = horse->jump.does == HORSE_JUMP_FLIES && horse->jump.since_s == 0 &&
                                !hoof_is_fore(i);
        horse->was_down[i] = hoof->planted;
        if (!lands && !pushes_off) {
            continue;
        }
        HorseTrack track = track_of(sim, hoof);
        const Vec2 at = { hoof->at.x, hoof->at.y };
        const Vec2 along = vec2_rot((Vec2){ HOOF_SPLASH_HALF_M, 0 }, track.heading_rad);
        const float falls_mps = fmaxf(horse->walker.speed_mps, track.hard * HARDEST_MPS);
        if (sim_splash(sim, &(Splash){ hoof->at, along, HOOF_KG, falls_mps })) {
            track.ground = FOOTING_WATER;
        } else if (track.ground == FOOTING_SNOW) {
            snow_tread_hoof(&sim->snow, &sim->terrain, at, track.heading_rad);
        }
        tracks->all[tracks->count++ % HORSE_TRACKS_MAX] = track;
    }
}

uint32_t sim_horse_hash(const Sim *sim, uint32_t hash) {
    return ride_hash(horse_hash(hash, &sim->horse), &sim->ride);
}
