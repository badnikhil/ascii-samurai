#include "sim.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bamboo_fall.h"
#include "fnv.h"
#include "grass_bodies.h"
#include "grass_growth.h"
#include "grass_trail.h"
#include "grass_wind.h"
#include "physics_constants.h"
#include "rng.h"
#include "sim_arrows.h"
#include "sim_bell.h"
#include "sim_boat.h"
#include "sim_deer.h"
#include "sim_fowl.h"
#include "sim_fireworks.h"
#include "sim_horse.h"
#include "sim_snow.h"
#include "sim_rope_bridge.h"
#include "sim_splash.h"
#include "sim_storm.h"
#include "sim_flash.h"
#include "sim_folk.h"
#include "sim_grass.h"
#include "sim_grass_fire.h"
#include "sim_hero.h"
#include "sim_lantern.h"
#include "sim_jars.h"
#include "sim_koi.h"
#include "sim_whet.h"
#include "sim_screens.h"
#include "sim_wood.h"
#include "sim_house.h"

#define STILL_MPS 0.05f     /* of a stone in a pond */
#define FALL_ASKS_STEPS 64u /* so often how much it has rained: 40 us */
#define PERCENT 100.0f
/* the pond keeps some sixteen rings for 3 s, and the koi need some */

static void settle_weather(Sim *sim);
static void sky_of_moment(Sim *sim);
static GroundRect ground_extent_of(const Terrain *terrain);
static Vec2 activity_centre(const Sim *sim);
static void blade_meets_bamboo(Sim *sim);
static BambooAround bamboo_around(Sim *sim);
static void sink_stones(Sim *sim);
static void fireflies_live(Sim *sim);

bool sim_init(Sim *sim, const SimConfig *config) {
    return sim_init_with_terrain(sim, config, SIM_TERRAIN_POSTS_X, SIM_TERRAIN_POSTS_Y);
}

/* Zeroed first, so that a system whose init fails can leave through sim_shutdown while the
 * systems after it are still untouched. */
bool sim_init_with_terrain(Sim *sim, const SimConfig *config, int32_t posts_x, int32_t posts_y) {
    memset(sim, 0, sizeof *sim);
    sim->seed = config->seed;
    sim->hero_entity = SIM_NO_HERO;
    /*  0 terrain */
    bool island = config->ground == SIM_GROUND_ISLAND;
    if (!(island ? terrain_generate(&sim->terrain, config->seed)
                 : terrain_init(&sim->terrain, posts_x, posts_y))) {
        goto fail;
    }
    const PlacesConfig places = { config->seed, { ISLAND_HOME_X_M, ISLAND_HOME_Y_M } };
    if (island && !biomes_make(&sim->biomes, &sim->terrain, &places)) {
        goto fail;
    }
    if (island) {
        waterfall_make(&sim->waterfall, &sim->terrain, &sim->biomes);
        fall_rock_make(&sim->fall_rock, &sim->waterfall, &sim->terrain);
        fall_flow_make(&sim->fall_flow, &sim->waterfall, &sim->fall_rock);
        sim->river_pool = river_pool_find(sim_land(sim), &sim->waterfall);
    }
    /*  1 clock and calendar */
    clock_init(&sim->clock);
    /*  2 sky */
    stars_init(&sim->stars, config->seed);
    /*  3 atmosphere, clouds */
    atmosphere_init(&sim->atmosphere,
                    &(AtmosphereConfig){ rng_stream_seed(config->seed, RNG_STREAM_ATMOSPHERE),
                                         (float)config->rain_pct / PERCENT },
                    clock_calendar_day(&sim->clock));
    sky_of_moment(sim);
    storm_init(&sim->storm, rng_stream_seed(config->seed, RNG_STREAM_STORM));
    /*  4 wind field */
    wind_init(&sim->wind, rng_stream_seed(config->seed, RNG_STREAM_WIND), activity_centre(sim),
              sim->atmosphere.wind_mean_mps);
    /*  5 agents decide */
    hero_init(&sim->hero);
    deer_init(&sim->deer, rng_stream_seed(config->seed, RNG_STREAM_DEER));
    horse_init(&sim->horse, rng_stream_seed(config->seed, RNG_STREAM_DEER) + 1);
    villagers_init(&sim->villagers, rng_stream_seed(config->seed, RNG_STREAM_VILLAGERS));
    /*  6 bodies */
    world_init(&sim->world, config->seed);
    sim->hero_body = BODY_NONE;
    if (!colliders_init(&sim->colliders, COLLIDERS_DEFAULT_CAPACITY) ||
        !bodies_init(&sim->bodies,
                     &(BodiesConfig){ BODIES_DEFAULT_CAPACITY, AIR_DENSITY_KGM3, true })) {
        goto fail;
    }
    fall_rock_add_colliders(&sim->fall_rock, &sim->colliders);
    /*  7 hero body */
    /*  8 vegetation */
    if (!ground_init(&sim->ground, ground_extent_of(&sim->terrain), &sim->clock)) {
        goto fail;
    }
    if (!grass_init(&sim->grass, &sim->ground, rng_stream_seed(config->seed, RNG_STREAM_GRASS))) {
        goto fail;
    }
    if (!bamboo_plant(&sim->bamboo, sim_land(sim), &sim->colliders,
                      rng_stream_seed(config->seed, RNG_STREAM_BAMBOO))) {
        goto fail;
    }
    if (!trees_init(&sim->trees, TREES_DEFAULT_CAPACITY)) {
        goto fail;
    }
    /*  9 precipitation */
    rain_init(&sim->rain, rng_stream_seed(config->seed, RNG_STREAM_RAIN));
    /* 10 water */
    if (!puddles_init(&sim->puddles, &sim->ground,
                      rng_stream_seed(config->seed, RNG_STREAM_PUDDLES))) {
        goto fail;
    }
    koi_init(&sim->koi, rng_stream_seed(config->seed, RNG_STREAM_KOI));
    koi_catch_init(&sim->koi_catch, rng_stream_seed(config->seed, RNG_STREAM_KOI) + 1);
    /* 11 ground */
    if (!snow_init(&sim->snow) || !bamboo_snow_init(&sim->bamboo_snow) ||
        !snow_trees_init(&sim->snow_trees, sim->trees.capacity)) {
        goto fail;
    }
    /* 12 fire */
    if (!grass_fire_init(&sim->grass_fire, &sim->ground)) {
        goto fail;
    }
    /* 13 objects */
    /* 14 particles */
    if (!clippings_init(&sim->clippings)) {
        goto fail;
    }
    fireflies_init(&sim->fireflies, rng_stream_seed(config->seed, RNG_STREAM_FIREFLIES));
    /* 15 light sources */
    return true;
fail:
    sim_shutdown(sim);
    return false;
}

/* The init order backwards, then zeroed: a second shutdown finds nothing to free. */
void sim_shutdown(Sim *sim) {
    /* 15 light sources */
    /* 14 particles */
    clippings_shutdown(&sim->clippings);
    /* 13 objects */
    /* 12 fire */
    grass_fire_shutdown(&sim->grass_fire);
    /* 11 ground */
    snow_trees_shutdown(&sim->snow_trees);
    bamboo_snow_shutdown(&sim->bamboo_snow);
    snow_shutdown(&sim->snow);
    /* 10 water */
    puddles_shutdown(&sim->puddles);
    /*  9 precipitation */
    /*  8 vegetation */
    trees_shutdown(&sim->trees);
    bamboo_shutdown(&sim->bamboo);
    grass_shutdown(&sim->grass);
    ground_shutdown(&sim->ground);
    /*  7 hero body */
    exchange_free(&sim->exchange);
    hero_sword_forget(sim->lessons);
    hero_walk_forget(sim->walk);
    hero_walk_forget(sim->folk_walk);
    /*  6 bodies */
    bodies_shutdown(&sim->bodies);
    colliders_shutdown(&sim->colliders);
    /*  5 agents decide */
    /*  4 wind field */
    /*  3 atmosphere, clouds */
    /*  2 sky */
    /*  1 clock and calendar */
    /*  0 terrain */
    biomes_free(&sim->biomes);
    terrain_shutdown(&sim->terrain);
    memset(sim, 0, sizeof *sim);
}

/* On the calendar. When that is held still, as in a take, she gets as wet as at the usual pace. */
static float rains_for_s(const Sim *sim) {
    const float step_s = clock_calendar_dt_s(&sim->clock);
    return step_s > 0 ? step_s : SIM_DT_S * CLOCK_TIME_SCALE_DEFAULT;
}

/* The order is the contract between systems: a system reads what ran earlier in the same step,
 * or the previous step's values of what runs later. The terrain (0) has no step. Camera follow
 * (16) is view state: the caller steps it after sim_step. */
void sim_step(Sim *sim, const Input *in) {
    const Input none = input_neutral();
    const Input after_ride = sim_ride_input(sim, in);
    const Input after_boat = sim_boat_input(sim, &after_ride);
    const Input after_bell = sim_bell_input(sim, &after_boat);
    const Input after_archery = sim_archery_decide(sim, &after_bell);
    const Input after_house = sim_house_step(sim, &after_archery);
    in = sim->sit.sits || sim->duel.runs || sim->exchange.runs ? &none : &after_house;
    const bool is_out = sim->sword.move == MOVE_GUARD || sim->sword.move == MOVE_CARRY;
    const Input hers = hero_swim_input(&sim->swim, in, is_out);
    in = &hers;
    /* E at the water: after dark at a river a lantern, else a stone to skip where one lies, else her
     * whetstone: in gardens there are none */
    const bool grinds = whetstone_runs(&sim->whetstone);
    const Input left = grinds ? *in : sim_lantern_input(sim, in);
    const Input empty = sim_skim_decide(sim, grinds ? &none : &left);
    if (sim->skim.does == SKIM_IDLE) {
        sim_whet_keys(sim, &left);
    }
    in = whetstone_runs(&sim->whetstone) ? &none : &empty;
    /*  1 clock and calendar */
    clock_step(&sim->clock);
    /*  2 sky: under the clouds, so after them */
    /*  3 atmosphere, clouds */
    atmosphere_step(&sim->atmosphere, clock_calendar_day(&sim->clock), SIM_DT_S);
    sky_of_moment(sim);
    /*  4 wind field */
    wind_step(&sim->wind, activity_centre(sim), sim->atmosphere.wind_mean_mps, SIM_DT_S);
    sim_storm_step(sim);
    /*  5 agents decide */
    const SurfaceQuery surface = surface_uniform(&SURFACE_SHORT_GRASS);
    const Input rest = sim_koi_input(sim, in); /* what her hand does not take */
    in = &rest;
    sim_hero_apply_throw(sim, in); /* before the new step: with the speed she really has */
    if (!sim->whetstone.has_blade) {
        hero_sword_step(&sim->sword, in, sim->gait.running || ride_carries(&sim->ride), SIM_DT_S);
    }
    sim_rain_call_step(sim);
    sim_flash_step(sim, in);
    const Entity hero_before = sim_hero_apply_input(sim, in, &surface);
    sim_hero_step_bow(sim, in);
    sim_deer_step(sim);
    sim_fowl_step(sim);
    sim_horse_step(sim);
    sim_boat_step(sim);
    sim_fireworks_step(sim, in);
    const VillagersAround folk_around = sim_folk_around(sim);
    villagers_walk(&sim->villagers, &folk_around);
    /*  6 bodies */
    sim_rope_bridge_step(sim); /* it takes along who stands on it */
    world_step(&sim->world, &sim->terrain, &sim->colliders, SIM_DT_S);
    sim_rope_bridge_hold(sim);
    if (sim->hero_entity != SIM_NO_HERO) {
        deer_keep_out(&sim->deer, &sim->world.ents[sim->hero_entity]);
    }
    sim_ride_carry(sim);
    sim_boat_carry(sim);
    sim_hero_carry_body(sim);
    SurfaceProps lawns[GRASS_LENGTHS];
    const SurfaceQuery ground = sim_surface_by_grass(&sim->grass, lawns);
    bodies_step(&sim->bodies, &(BodySurroundings){ &sim->terrain, &ground, &sim->colliders },
                SIM_DT_S);
    const FallWater water = sim_fall_water(sim);
    fall_carry_bodies(&water, &sim->bodies, SIM_DT_S);
    /* nothing on the ground pushes her in the saddle or in the boat */
    if (!ride_carries(&sim->ride) && !aboard_carries(&sim->aboard)) {
        sim_hero_end_step(sim, &hero_before);
    }
    villagers_feel(&sim->villagers, &folk_around);
    /*  7 hero body */
    knocker_hand_wish(&sim->knocker_hand, &sim->knocker, &sim->gait.body,
                      in->held[ACT_INTERACT] && sim->sword.move == MOVE_SHEATHED, SIM_DT_S);
    sim_hero_body_step(sim, &water);
    villagers_pose(&sim->villagers, &folk_around);
    sim_bell_folk_arms(sim);
    /*  8 vegetation */
    ground_step(&sim->ground, activity_centre(sim), &sim->clock);
    grass_step_trail(&sim->grass, &sim->clock);
    grass_step_growth(&sim->grass, &sim->clock);
    grass_step_wind(&sim->grass, &sim->wind);
    grass_step(&sim->grass, SIM_DT_S);
    sim_bodies_touch_grass(sim);
    sim_blade_meets_grass(sim);
    sim_flash_world(sim);
    bamboo_set_day(&sim->bamboo, &sim->colliders, sim->clock.day_of_year);
    blade_meets_bamboo(sim);
    bamboo_step(&sim->bamboo, &sim->wind, activity_centre(sim), SIM_DT_S);
    trees_step(&sim->trees, &sim->wind, activity_centre(sim), SIM_DT_S);
    const BambooAround around_bamboo = bamboo_around(sim);
    bamboo_fall_step(&sim->bamboo, &sim->colliders, &around_bamboo, SIM_DT_S);
    /*  9 precipitation */
    rain_step(&sim->rain,
              &(RainAround){ &sim->atmosphere, &sim->wind, &sim->terrain, &sim->colliders,
                             activity_centre(sim), sim->clock.step, &sim->village,
                             &sim->roof_fires },
              SIM_DT_S);
    wetness_step(&sim->wetness, &sim->atmosphere, rain_rate_at(&sim->rain, activity_centre(sim)),
                 rains_for_s(sim) / (float)CLOCK_HOUR_S, SIM_DT_S);
    /* 10 water */
    puddles_step(&sim->puddles,
                 &(PuddlesAround){ &sim->atmosphere, &sim->sky, &sim->terrain, &sim->colliders,
                                   &sim->grass, &sim->rain, &sim->clock, &sim->biomes });
    if (sim->hero_entity != SIM_NO_HERO) {
        puddles_tread(&sim->puddles, &sim->gait, &sim->rain);
    }
    sim_koi_step(sim);
    sim_knocker_step(sim);
    sim_lanterns_step(sim);
    sim_splash_stones(sim);
    sink_stones(sim);
    if (sim->waterfall.is_there && sim->clock.step % FALL_ASKS_STEPS == 0) {
        const double now = clock_calendar_day(&sim->clock);
        const float rain_mm =
            atmosphere_sum(&sim->atmosphere, now - FALL_REMEMBERS_DAYS, now).rain_mm;
        waterfall_follow_rain(&sim->waterfall, rain_mm);
    }
    /* 11 ground */
    snow_step(&sim->snow, &(SnowAround){ &sim->atmosphere, &sim->sky, &sim->terrain, &sim->rain,
                                         &sim->village, &sim->fires, &sim->clock });
    if (sim->hero_entity != SIM_NO_HERO && snow_lies(&sim->snow)) {
        const Vec3 goes = sim->world.ents[sim->hero_entity].vel;
        snow_tread(&sim->snow, &sim->terrain, &sim->gait, hypotf(goes.x, goes.y));
    }
    sim_horse_treads(sim);
    bamboo_snow_step(&sim->bamboo_snow, &sim->bamboo, &sim->snow,
                     clock_calendar_dt_s(&sim->clock) / (float)CLOCK_HOUR_S, SIM_DT_S);
    /* 12 fire */
    fires_tend(&sim->fires, sim->sky.sun_dir.z, false);
    fires_step(&sim->fires, sim->rain.rate_mm_h, SIM_DT_S);
    sim_grass_fire_step(sim);
    /* 13 objects */
    sim_skim_step(sim);
    sim_archery_step(sim);
    sim_arrows_step(sim);
    sim_jars_step(sim);
    sim_bell_step(sim);
    sim_wood_step(sim);
    sim_snow_step(sim, activity_centre(sim));
    sim_screens_step(sim);
    sim_rope_bridge_struck(sim);
    /* 14 particles */
    clippings_step(&sim->clippings, &sim->wind, &sim->terrain, SIM_DT_S);
    fireflies_live(sim);
    /* 15 light sources */
}

void sim_set_calendar(Sim *sim, int32_t day_of_year, double day_s) {
    clock_set_calendar(&sim->clock, day_of_year, day_s);
    settle_weather(sim);
    fires_tend(&sim->fires, sim->sky.sun_dir.z, true);
}

void sim_set_rain_pct(Sim *sim, int32_t rain_pct) {
    atmosphere_set_rain_share(&sim->atmosphere, (float)rain_pct / PERCENT);
}

void sim_hold_weather(Sim *sim, Regime regime) {
    atmosphere_hold(&sim->atmosphere, regime);
    settle_weather(sim);
}

void sim_hold_rain(Sim *sim, float rate_mm_h) {
    atmosphere_hold_rain(&sim->atmosphere, rate_mm_h);
    settle_weather(sim);
}

void sim_hold_snow(Sim *sim, float rate_mm_h, float temp_c) {
    atmosphere_hold_snow(&sim->atmosphere, rate_mm_h, temp_c);
    settle_weather(sim);
}

uint32_t sim_hash(const Sim *sim) {
    /* a line for each, so that branches do not meet */
    /* clang-format off */
    const uint32_t parts[] = {
        sim->seed,
        /*  0 terrain */
        terrain_hash(&sim->terrain),
        biomes_hash(&sim->biomes),
        sim->waterfall.hash,
        sim->fall_rock.hash,
        /*  1 clock and calendar */
        clock_hash(&sim->clock),
        /*  2 sky: worked out from the clock, the seed and the clouds alone */
        /*  3 atmosphere, clouds */
        atmosphere_hash(&sim->atmosphere),
        /*  4 wind field */
        wind_hash(&sim->wind),
        /*  5 agents decide */
        (uint32_t)sim->hero_entity,
        hero_hash(&sim->hero),
        deer_hash(&sim->deer),
        villagers_hash(&sim->villagers),
        /*  6 bodies */
        colliders_hash(&sim->colliders),
        world_hash(&sim->world),
        bodies_hash(&sim->bodies),
        (uint32_t)sim->hero_body,
        stones_hash(&sim->stones),
        /*  7 hero body */
        hero_gait_hash(&sim->gait) ^ hero_swim_hash(&sim->swim), /* 0 while she is dry */
        hero_sword_hash(&sim->sword) ^ sim_flash_hash(sim),
        fnv1a_bytes(FNV1A_OFFSET_BASIS, &sim->bow, sizeof sim->bow),
        hero_cloth_hash(&sim->outfit),
        fnv1a_bytes(FNV1A_OFFSET_BASIS, &sim->bow, sizeof sim->bow),
        hero_sit_hash(&sim->sit),
        hero_kneel_hash(&sim->kneel),
        blade_edge_hash(&sim->edge),
        whetstone_hash(&sim->whetstone),
        hero_seiza_hash(&sim->seiza),
        duel_hash(&sim->duel),
        fight_world_hash(&sim->fight_world),
        /*  8 vegetation */
        ground_hash(&sim->ground),
        grass_hash(&sim->grass),
        bamboo_hash(&sim->bamboo),
        trees_hash(&sim->trees),
        /*  9 precipitation */
        rain_hash(&sim->rain),
        /* 10 water */
        puddles_hash(&sim->puddles),
        koi_hash(&sim->koi),
        water_knocker_hash(&sim->knocker),
        knocker_hand_hash(&sim->knocker_hand),
        river_lanterns_hash(&sim->lanterns),
        fnv1a_bytes(FNV1A_OFFSET_BASIS, &sim->lantern_hand.time_s, sizeof(float)),
        koi_catch_hash(&sim->koi_catch),
        fnv1a_bytes(FNV1A_OFFSET_BASIS, &sim->waterfall.fullness, sizeof sim->waterfall.fullness),
        /* 11 ground */
        snow_hash(&sim->snow),
        bamboo_snow_hash(&sim->bamboo_snow),
        /* 12 fire */
        /* 13 objects */
        katana_hash(&sim->thrown),
        skim_hash(&sim->skim),
        house_hash(&sim->house),
        /* 14 particles */
        clippings_hash(&sim->clippings),
        fireflies_hash(&sim->fireflies),
        /* 15 light sources */
    };
    /* clang-format on */
    /* 3 lightning, 12 fire, 13 wood, 15 lamps, the horse, the boat: only when there are any, so that older
     * hashes stand */
    const uint32_t base = sim_horse_hash(sim, fnv1a_bytes(FNV1A_OFFSET_BASIS, parts, sizeof parts));
    const uint32_t birds = fowls_hash(base, &sim->fowls);
    const uint32_t hard = jars_hash(wood_hash(&sim->wood, storm_hash(birds, &sim->storm)), &sim->jars);
    const uint32_t hash = screens_hash(hard, &sim->screens);
    const uint32_t fires = grass_fire_hash(fires_hash(hash, &sim->fires), &sim->grass_fire);
    const uint32_t flying = fire_brands_hash(fires, &sim->fire_brands);
    const uint32_t wet = thrown_water_hash(roof_fires_hash(flying, &sim->roof_fires), &sim->thrown_water);
    const uint32_t houses = fireworks_hash(wet, &sim->fireworks);
    const uint32_t bow = arrows_hash(archery_hash(houses, &sim->archery), &sim->arrows);
    const uint32_t lamps = lamp_orders_hash(sim_snow_hash(bow, sim), &sim->lamp_orders);
    const uint32_t boat = boat_hash(rain_call_hash(lamps, &sim->rain_call), &sim->boat);
    return bell_hash(rope_bridge_hash(boat, &sim->bridge), &sim->bell);
}

uint32_t sim_seed(const Sim *sim) {
    return sim->seed;
}

uint32_t sim_step_count(const Sim *sim) {
    return sim->clock.step;
}

double sim_time_s(const Sim *sim) {
    return (double)sim->clock.step / SIM_HZ;
}

const SimClock *sim_clock(const Sim *sim) {
    return &sim->clock;
}

const SkyLight *sim_sky(const Sim *sim) {
    return &sim->sky;
}

const Atmosphere *sim_atmosphere(const Sim *sim) {
    return &sim->atmosphere;
}

/* a wind that follows the weather starts anew, for it would take a minute to get there */
static void settle_weather(Sim *sim) {
    atmosphere_settle(&sim->atmosphere, clock_calendar_day(&sim->clock));
    sky_of_moment(sim);
    rain_settle(&sim->rain);
    snow_settle(&sim->snow);
    if (!sim->wind.mean_is_held) {
        wind_init(&sim->wind, sim->wind.seed, activity_centre(sim), sim->atmosphere.wind_mean_mps);
    }
}

static void sky_of_moment(Sim *sim) {
    const SkyLight clear = sky_light_at(&sim->clock);
    const float cover = rain_call_cover_over_her(&sim->rain_call, sim->atmosphere.cloud_cover);
    sim->sky = sky_light_under_clouds(&clear, cover);
}

/* a metre per post, from the world origin, rounded up to whole tiles */
static GroundRect ground_extent_of(const Terrain *terrain) {
    const int32_t tiles_x = (int32_t)ceilf((float)terrain->posts_x * GROUND_TILES_PER_M);
    const int32_t tiles_y = (int32_t)ceilf((float)terrain->posts_y * GROUND_TILES_PER_M);
    return (GroundRect){ 0, 0, tiles_x * GROUND_TILE_CELLS, tiles_y * GROUND_TILE_CELLS };
}

/* where the systems that work only around the hero do so; without one, the middle of the map */
static Vec2 activity_centre(const Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (Vec2){ (float)sim->terrain.posts_x * 0.5f, (float)sim->terrain.posts_y * 0.5f };
    }
    const Vec3 hero = sim->world.ents[sim->hero_entity].pos;
    return (Vec2){ hero.x, hero.y };
}

static void blade_meets_bamboo(Sim *sim) {
    const HeroSword *sword = &sim->sword;
    if (sim->hero_entity != SIM_NO_HERO && !sim->duel.runs && sword->steps_since_strike == 0) {
        const Vec3 tip_mps =
            vec3_scale(vec3_sub(sword->sweep.tip, sword->sweep.prev_tip), 1 / SIM_DT_S);
        const BambooAround around = bamboo_around(sim);
        bamboo_feel_blade(&sim->bamboo, &sim->colliders, &sword->last_strike, tip_mps, &around);
    }
}

static BambooAround bamboo_around(Sim *sim) {
    const bool has_her = sim->hero_entity != SIM_NO_HERO;
    return (BambooAround){ .wind = &sim->wind,
                           .terrain = &sim->terrain,
                           .leaves = &sim->clippings,
                           .her = has_her ? &sim->world.ents[sim->hero_entity].pos : NULL,
                           .calendar_day = (float)clock_calendar_day(&sim->clock) };
}

/* The ground under a pond does not know of its water. What has gone in stays where it went in. */
static void sink_stones(Sim *sim) {
    const Stones *stones = &sim->stones;
    const int32_t count = stones->thrown < STONES_MAX ? stones->thrown : STONES_MAX;
    for (int32_t i = 0; i < count && sim->koi.pond.half_m.x > 0; i++) {
        const BodyId id = stones->ids[i];
        const Vec2 mps = { sim->bodies.vel_x[id], sim->bodies.vel_y[id] };
        const bool is_moving = vec2_len(mps) > STILL_MPS || sim->bodies.vel_z[id] > STILL_MPS;
        if (is_moving && koi_covers(&sim->koi.pond, bodies_pos_at(&sim->bodies, id, 1))) {
            const Vec3 sinks = { 0, 0, fminf(sim->bodies.vel_z[id], 0) };
            (void)bodies_set_velocity(&sim->bodies, id, sinks);
        }
    }
}
static void fireflies_live(Sim *sim) {
    const HeroMotion her = sim_hero_motion(sim);
    const FirefliesAround around = {
        .centre_m = activity_centre(sim),
        .has_her = sim->hero_entity != SIM_NO_HERO,
        .her_mps = { her.vel.x, her.vel.y },
        .clock = &sim->clock,
        .sky = &sim->sky,
        .air = &sim->atmosphere,
        .wind = &sim->wind,
        .land = sim_land(sim),
        .grass = &sim->grass,
        .pond = &sim->koi.pond,
        .fire = &sim->grass_fire,
        .colliders = &sim->colliders,
    };
    fireflies_step(&sim->fireflies, &around, SIM_DT_S);
}
