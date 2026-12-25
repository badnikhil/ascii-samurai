#include "sim.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "grass_bodies.h"
#include "grass_cut.h"
#include "grass_growth.h"
#include "grass_shock.h"
#include "grass_trail.h"
#include "grass_wind.h"
#include "hero_distance.h"
#include "physics_constants.h"
#include "rng.h"

#define STILL_MPS 0.05f     /* of a stone in a pond */
#define FALL_ASKS_STEPS 64u /* so often how much it has rained: 40 us */
#define BOWS_SINK_M 0.11f   /* TASTE: under a load as heavy as she is */
#define BOWS_LEAN 0.16f
#define HERO_SOLE_WIDTH_M 0.09f
#define HERO_SOLE_M2 0.022f /* 25 cm long */
/* A foot on its way bends the shoots under it over, and some of them fold: as many as this part of
 * the pressure of one that is down would lay. Not measured. */
#define SWING_PART 0.5f
#define SWING_IN_GRASS_M 0.3f    /* unless it is higher than this */
#define HERO_LEG_RADIUS_M 0.06f  /* the calf */
#define HERO_HIPS_RADIUS_M 0.17f /* and the thighs under them */
enum { HERO_GRASS_PARTS = SIDE_COUNT + 1, HERO_TREADS = 2 * SIDE_COUNT };
#define PERCENT 100.0f
#define HERO_RUNS_ABOVE_MPS 2.0f
#define LEG_AHEAD_S 0.5f /* a step of hers: so far ahead she has not trodden yet */
#define ON_TERRAIN_M 0.01f
#define BLADE_RESTS_MPS 0.1f /* slower than this it pushes no grass */
/* What rolls bends the shoots in its way flat. Per square metre and metre of their length that is
 * 10 J (their weight, 0.7 kg, and their frequency, 1 Hz, estimated): for a stone of 10 cm and
 * 1.4 kg a drag of 0.07 of its weight. */
#define ROLLING_RESISTANCE_PER_M 0.07f
enum { GRASS_LENGTHS = UINT8_MAX + 1 }; /* the values of the field of lengths, cm */

static void settle_weather(Sim *sim);
static void sky_of_moment(Sim *sim);
static GroundRect ground_extent_of(const Terrain *terrain);
static void hero_apply_throw(Sim *sim, const Input *in);
static Entity hero_apply_input(Sim *sim, const Input *in, const SurfaceQuery *surface);
static float grass_before(const Grass *grass, const Entity *hero);
static float load_on(const FallWater *water, const Entity *hero);
static void bow_under(HeroStance *stance, float load_n);
static void shock_goes_on(Sim *sim);
static void hero_carry_body(Sim *sim);
static SurfaceQuery surface_by_grass(const Grass *grass, SurfaceProps out_lawns[GRASS_LENGTHS]);
static void bodies_touch_grass(Sim *sim);
static void blade_meets_grass(Sim *sim);
static BladeCut way_of_blade(const SwordSweep *sweep);
static void hero_parts_in_grass(const Skeleton *body, BodyProxy out_parts[HERO_GRASS_PARTS]);
static BodyProxy post_of(Vec3 before, Vec3 now, float radius_m);
static bool stands_on_terrain(const Sim *sim, const Entity *e);
static int32_t hero_treads(const Sim *sim, GrassTread out_treads[HERO_TREADS]);
static float weights_on_sole(float speed_mps);
static void hero_end_step(Sim *sim, const Entity *before);
static void stand_gait_still(Sim *sim);
static Vec2 activity_centre(const Sim *sim);
static void duel_goes_on(Sim *sim);
static void world_answers_her(Sim *sim);
static void sink_stones(Sim *sim);
static void koi_live(Sim *sim);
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
    /*  4 wind field */
    wind_init(&sim->wind, rng_stream_seed(config->seed, RNG_STREAM_WIND), activity_centre(sim),
              sim->atmosphere.wind_mean_mps);
    /*  5 agents decide */
    hero_init(&sim->hero);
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
    /*  9 precipitation */
    rain_init(&sim->rain, rng_stream_seed(config->seed, RNG_STREAM_RAIN));
    /* 10 water */
    if (!puddles_init(&sim->puddles, &sim->ground,
                      rng_stream_seed(config->seed, RNG_STREAM_PUDDLES))) {
        goto fail;
    }
    koi_init(&sim->koi, rng_stream_seed(config->seed, RNG_STREAM_KOI));
    /* 11 ground */
    /* 12 fire */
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
    /* 11 ground */
    /* 10 water */
    puddles_shutdown(&sim->puddles);
    /*  9 precipitation */
    /*  8 vegetation */
    bamboo_shutdown(&sim->bamboo);
    grass_shutdown(&sim->grass);
    ground_shutdown(&sim->ground);
    /*  7 hero body */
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

void sim_set_hero(Sim *sim, int32_t entity) {
    bool is_entity = entity >= 0 && entity < sim->world.nents;
    sim->hero_entity = is_entity ? entity : SIM_NO_HERO;
    if (sim->hero_body != BODY_NONE) {
        bodies_remove(&sim->bodies, sim->hero_body);
    }
    sim->hero_body = is_entity ? hero_body_add(&sim->bodies, &sim->world.ents[entity]) : BODY_NONE;
    stand_gait_still(sim);
}

void sim_begin_duel(Sim *sim, uint32_t seed, Vec2 place, Vec2 way) {
    sim_place_hero(sim, place);
    duel_begin(&sim->duel, &sim->terrain, seed, place, way);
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

/* The order is the contract between systems: a system reads what ran earlier in the same step,
 * or the previous step's values of what runs later. The terrain (0) has no step. Camera follow
 * (16) is view state: the caller steps it after sim_step. */
void sim_step(Sim *sim, const Input *in) {
    const Input none = input_neutral();
    in = sim->sit.sits || sim->duel.runs ? &none : in;
    /*  1 clock and calendar */
    clock_step(&sim->clock);
    /*  2 sky: under the clouds, so after them */
    /*  3 atmosphere, clouds */
    atmosphere_step(&sim->atmosphere, clock_calendar_day(&sim->clock), SIM_DT_S);
    sky_of_moment(sim);
    /*  4 wind field */
    wind_step(&sim->wind, activity_centre(sim), sim->atmosphere.wind_mean_mps, SIM_DT_S);
    /*  5 agents decide */
    const SurfaceQuery surface = surface_uniform(&SURFACE_SHORT_GRASS);
    hero_apply_throw(sim, in); /* before the new step: with the speed she really has */
    hero_sword_step(&sim->sword, in, sim->gait.running, SIM_DT_S);
    const Entity hero_before = hero_apply_input(sim, in, &surface);
    /*  6 bodies */
    world_step(&sim->world, &sim->terrain, &sim->colliders, SIM_DT_S);
    hero_carry_body(sim);
    SurfaceProps lawns[GRASS_LENGTHS];
    const SurfaceQuery ground = surface_by_grass(&sim->grass, lawns);
    bodies_step(&sim->bodies, &(BodySurroundings){ &sim->terrain, &ground, &sim->colliders },
                SIM_DT_S);
    const FallWater water = sim_fall_water(sim);
    fall_carry_bodies(&water, &sim->bodies, SIM_DT_S);
    hero_end_step(sim, &hero_before);
    /*  7 hero body */
    if (sim->duel.runs && sim->hero_entity != SIM_NO_HERO) {
        duel_goes_on(sim);
    } else if (sim->hero_entity != SIM_NO_HERO) {
        const HeroMotion motion = sim_hero_motion(sim);
        sim->gait.stance = hero_sword_stance(&sim->sword);
        bow_under(&sim->gait.stance, load_on(&water, &sim->world.ents[sim->hero_entity]));
        hero_gait_step(&sim->gait, &motion, &(EntitySurroundings){ &sim->terrain, &sim->colliders },
                       SIM_DT_S);
        const SwordSurroundings near = { &sim->terrain, &sim->colliders, &sim->bodies };
        hero_sword_hold(&sim->sword, &sim->gait.body, &near, SIM_DT_S);
        katana_step(&sim->thrown, SIM_DT_S);
        bandits_step(&sim->bandits, &sim->terrain, sim->wind.mean_mps, SIM_DT_S);
        if (sim->sit.sits) {
            hero_sit_step(&sim->sit, &sim->gait.body, &sim->thrown, SIM_DT_S);
            shock_goes_on(sim);
        }
        hero_cloth_step(&sim->outfit, &sim->gait.body, &sim->wind, &sim->terrain, SIM_DT_S);
    }
    /*  8 vegetation */
    ground_step(&sim->ground, activity_centre(sim), &sim->clock);
    grass_step_trail(&sim->grass, &sim->clock);
    grass_step_growth(&sim->grass, &sim->clock);
    grass_step_wind(&sim->grass, &sim->wind);
    grass_step(&sim->grass, SIM_DT_S);
    bodies_touch_grass(sim);
    blade_meets_grass(sim);
    if (sim->duel.runs) {
        world_answers_her(sim);
    }
    bamboo_set_day(&sim->bamboo, &sim->colliders, sim->clock.day_of_year);
    bamboo_step(&sim->bamboo, &sim->wind, activity_centre(sim), SIM_DT_S);
    /*  9 precipitation */
    rain_step(&sim->rain,
              &(RainAround){ &sim->atmosphere, &sim->wind, &sim->terrain, &sim->colliders,
                             activity_centre(sim), sim->clock.step },
              SIM_DT_S);
    /* 10 water */
    puddles_step(&sim->puddles,
                 &(PuddlesAround){ &sim->atmosphere, &sim->sky, &sim->terrain, &sim->colliders,
                                   &sim->grass, &sim->rain, &sim->clock, &sim->biomes });
    if (sim->hero_entity != SIM_NO_HERO) {
        puddles_tread(&sim->puddles, &sim->gait, &sim->rain);
    }
    koi_live(sim);
    sink_stones(sim);
    if (sim->waterfall.is_there && sim->clock.step % FALL_ASKS_STEPS == 0) {
        const double now = clock_calendar_day(&sim->clock);
        const float rain_mm =
            atmosphere_sum(&sim->atmosphere, now - FALL_REMEMBERS_DAYS, now).rain_mm;
        waterfall_follow_rain(&sim->waterfall, rain_mm);
    }
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    clippings_step(&sim->clippings, &sim->wind, &sim->terrain, SIM_DT_S);
    fireflies_live(sim);
    /* 15 light sources */
}

void sim_set_calendar(Sim *sim, int32_t day_of_year, double day_s) {
    clock_set_calendar(&sim->clock, day_of_year, day_s);
    settle_weather(sim);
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
        /*  6 bodies */
        colliders_hash(&sim->colliders),
        world_hash(&sim->world),
        bodies_hash(&sim->bodies),
        (uint32_t)sim->hero_body,
        stones_hash(&sim->stones),
        /*  7 hero body */
        hero_gait_hash(&sim->gait),
        hero_sword_hash(&sim->sword),
        hero_cloth_hash(&sim->outfit),
        hero_sit_hash(&sim->sit),
        duel_hash(&sim->duel),
        fight_world_hash(&sim->fight_world),
        /*  8 vegetation */
        ground_hash(&sim->ground),
        grass_hash(&sim->grass),
        bamboo_hash(&sim->bamboo),
        /*  9 precipitation */
        rain_hash(&sim->rain),
        /* 10 water */
        puddles_hash(&sim->puddles),
        koi_hash(&sim->koi),
        fnv1a_bytes(FNV1A_OFFSET_BASIS, &sim->waterfall.fullness, sizeof sim->waterfall.fullness),
        /* 11 ground */
        /* 12 fire */
        /* 13 objects */
        katana_hash(&sim->thrown),
        /* 14 particles */
        clippings_hash(&sim->clippings),
        fireflies_hash(&sim->fireflies),
        /* 15 light sources */
    };
    /* clang-format on */
    return fnv1a_bytes(FNV1A_OFFSET_BASIS, parts, sizeof parts);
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

HeroMotion sim_hero_motion(const Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (HeroMotion){ 0 };
    }
    return hero_motion(&sim->hero, &sim->world.ents[sim->hero_entity]);
}

/* a wind that follows the weather starts anew, for it would take a minute to get there */
static void settle_weather(Sim *sim) {
    atmosphere_settle(&sim->atmosphere, clock_calendar_day(&sim->clock));
    sky_of_moment(sim);
    rain_settle(&sim->rain);
    if (!sim->wind.mean_is_held) {
        wind_init(&sim->wind, sim->wind.seed, activity_centre(sim), sim->atmosphere.wind_mean_mps);
    }
}

static void sky_of_moment(Sim *sim) {
    const SkyLight clear = sky_light_at(&sim->clock);
    sim->sky = sky_light_under_clouds(&clear, sim->atmosphere.cloud_cover);
}

/* a metre per post, from the world origin, rounded up to whole tiles */
static GroundRect ground_extent_of(const Terrain *terrain) {
    const int32_t tiles_x = (int32_t)ceilf((float)terrain->posts_x * GROUND_TILES_PER_M);
    const int32_t tiles_y = (int32_t)ceilf((float)terrain->posts_y * GROUND_TILES_PER_M);
    return (GroundRect){ 0, 0, tiles_x * GROUND_TILE_CELLS, tiles_y * GROUND_TILE_CELLS };
}

/* she as she sets out on the step; zeroed without a hero */
static Entity hero_apply_input(Sim *sim, const Input *in, const SurfaceQuery *surface) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (Entity){ 0 };
    }
    Entity *hero = &sim->world.ents[sim->hero_entity];
    const float grass_m = stands_on_terrain(sim, hero) ? grass_before(&sim->grass, hero) : 0;
    const FallWater water = sim_fall_water(sim);
    const Swordswoman she = { &sim->hero, &sim->sword, hero };
    const EntitySurroundings around = { &sim->terrain, &sim->colliders };
    Input hers = hero_keep_distance(&she, &around, in);
    if (SWORD_MOVES[sim->sword.move].hands_low_m > 0 && hero_sword_in_cut(&sim->sword)) {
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

static float load_on(const FallWater *water, const Entity *hero) {
    return fall_weight_n(water, hero->pos, hero->radius_m, hero->height_m);
}

/* knees and back give way under falling water, as under a load on the shoulders */
static void bow_under(HeroStance *stance, float load_n) {
    const float share = fminf(load_n / (HERO_MASS_KG * GRAVITY_MPS2), 1);
    stance->sink_m += BOWS_SINK_M * share;
    stance->lean += BOWS_LEAN * share;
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

/* the stone leaves the hand when the key is let go */
static void hero_apply_throw(Sim *sim, const Input *in) {
    if (sim->hero_entity != SIM_NO_HERO && in->released[ACT_THROW]) {
        StoneThrow how = { &sim->world.ents[sim->hero_entity], in->aim, in->throw_charge_s };
        stones_throw(&sim->stones, &how, &sim->bodies, &sim->colliders);
    }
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

static void hero_carry_body(Sim *sim) {
    if (sim->hero_body != BODY_NONE) {
        const HeroBody body = { &sim->bodies, sim->hero_body };
        hero_body_carry(body, &sim->world.ents[sim->hero_entity], SIM_DT_S);
    }
}

/* the ground by the length of its grass: a material for each centimetre */
static SurfaceQuery surface_by_grass(const Grass *grass, SurfaceProps out_lawns[GRASS_LENGTHS]) {
    for (int32_t cm = 0; cm < GRASS_LENGTHS; cm++) {
        out_lawns[cm] = SURFACE_SHORT_GRASS;
        out_lawns[cm].rolling_resistance += ROLLING_RESISTANCE_PER_M * GRASS_M_PER_CM * (float)cm;
    }
    const GroundGrid *grid = grass->grid;
    return (SurfaceQuery){ out_lawns, grass->length_cm, grid->cols, grid->rows,
                           GROUND_CELLS_PER_M };
}

/* Of the hero it is her legs and hips that push the grass aside, not the capsule that the other
 * bodies feel, and the feet that are down that tread on it. */
static void bodies_touch_grass(Sim *sim) {
    BodyProxy bodies[HERO_GRASS_PARTS + GRASS_MAX_OBSTACLES];
    GrassTread treads[HERO_TREADS];
    GrassTouch touch = { .terrain = &sim->terrain, .bodies = bodies, .treads = treads };
    BodyProxy *others = bodies;
    if (sim->hero_entity != SIM_NO_HERO) {
        hero_parts_in_grass(&sim->gait.body, bodies);
        others += HERO_GRASS_PARTS;
        touch.tread_count = hero_treads(sim, treads);
    }
    touch.body_count = (int32_t)(others - bodies) +
                       bodies_proxies(&sim->bodies, others, GRASS_MAX_OBSTACLES, sim->hero_body);
    grass_step_bodies(&sim->grass, &touch, SIM_DT_S);
}

/* In a blow the sword knows its way itself; on any other way, out of the sheath, it only pushes. */
static void blade_meets_grass(Sim *sim) {
    HeroSword *sword = &sim->sword;
    const bool is_out = sim->hero_entity != SIM_NO_HERO && sword->move != MOVE_SHEATHED &&
                        sword->move != MOVE_DRAW && sword->move != MOVE_SHEATHE;
    BladeCut pushes = { 0 };
    if (is_out && sword->cut.count == 0 && sword->sweep.tip_mps > BLADE_RESTS_MPS) {
        pushes = way_of_blade(&sword->sweep);
    }
    grass_step_cuts(&sim->grass, sword->cut.count > 0 ? &sword->cut : &pushes, &sim->terrain,
                    &sim->clippings);
}

static BladeCut way_of_blade(const SwordSweep *sweep) {
    const float per_s = 1 / SIM_DT_S;
    BladeWay way = { .edge_from = sweep->edge,
                     .edge_to = sweep->edge,
                     .vel_base = vec3_scale(vec3_sub(sweep->base, sweep->prev_base), per_s),
                     .vel_tip = vec3_scale(vec3_sub(sweep->tip, sweep->prev_tip), per_s),
                     .dt_s = SIM_DT_S };
    blade_way_through(&way, &(BladeLine){ sweep->prev_base, sweep->prev_tip },
                      &(BladeLine){ sweep->base, sweep->tip });
    BladeCut cut;
    cut_along(&cut, &way);
    return cut;
}

/* Upright posts: each leg through the middle of its shank, and the hips from half way down the
 * thighs, which only tall grass reaches. */
static void hero_parts_in_grass(const Skeleton *body, BodyProxy out_parts[HERO_GRASS_PARTS]) {
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Joint knee = joint_of(JOINT_KNEE, side), ankle = joint_of(JOINT_ANKLE, side);
        const Vec3 now = vec3_lerp(body->joint[ankle], body->joint[knee], 0.5f);
        const Vec3 before = vec3_lerp(body->prev[ankle], body->prev[knee], 0.5f);
        out_parts[side] = post_of(before, now, HERO_LEG_RADIUS_M);
        out_parts[side].foot.z = body->joint[ankle].z - ANKLE_HEIGHT_M;
    }
    const Vec3 hips = body->joint[JOINT_PELVIS];
    out_parts[SIDE_COUNT] = post_of(body->prev[JOINT_PELVIS], hips, HERO_HIPS_RADIUS_M);
    out_parts[SIDE_COUNT].foot.z = hips.z - THIGH_M / 2;
}

static BodyProxy post_of(Vec3 before, Vec3 now, float radius_m) {
    return (BodyProxy){ .foot = now,
                        .vel_mps = vec3_scale(vec3_sub(now, before), 1 / SIM_DT_S),
                        .radius_m = radius_m,
                        .height_m = STATURE_M };
}

/* and not on something solid that lies there */
static bool stands_on_terrain(const Sim *sim, const Entity *e) {
    const float ground_m = terrain_height(&sim->terrain, e->pos.x, e->pos.y);
    return e->grounded && e->pos.z < ground_m + ON_TERRAIN_M;
}

/* heel and ball of each foot that is down, or low enough on its way to go through the grass */
static int32_t hero_treads(const Sim *sim, GrassTread out_treads[HERO_TREADS]) {
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    const Vec2 vel = { hero->vel.x, hero->vel.y };
    const float pressure_pa =
        weights_on_sole(vec2_len(vel)) * HERO_MASS_KG * GRAVITY_MPS2 / HERO_SOLE_M2;
    const bool is_on_ground = stands_on_terrain(sim, hero);
    if (hero->grounded && !is_on_ground) {
        return 0; /* what she stands on keeps her feet out of the grass */
    }
    int32_t count = 0;
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const Joint soles[] = { joint_of(JOINT_ANKLE, side), joint_of(JOINT_BALL, side) };
        const bool is_down = sim->gait.foot[side].planted && is_on_ground;
        for (int32_t i = 0; i < 2; i++) {
            const Vec3 at = sim->gait.body.joint[soles[i]];
            if (is_down || at.z < terrain_height(&sim->terrain, at.x, at.y) + SWING_IN_GRASS_M) {
                out_treads[count++] =
                    (GrassTread){ .at_m = { at.x, at.y },
                                  .way_mps = vel,
                                  .half_width_m = HERO_SOLE_WIDTH_M / 2,
                                  .pressure_pa = is_down ? pressure_pa : SWING_PART * pressure_pa };
            }
        }
    }
    return count;
}

/* The peak force on a foot in body weights: walking 1.0 to 1.5 from 1 to 3 m/s, running 2.0 to 2.9
 * from 1.5 to 6 m/s (Nilsson and Thorstensson 1989). */
static float weights_on_sole(float speed_mps) {
    return speed_mps > HERO_RUNS_ABOVE_MPS ? 2.0f + 0.2f * (speed_mps - 1.5f)
                                           : 1.0f + 0.25f * fmaxf(speed_mps - 1.0f, 0);
}

static void hero_end_step(Sim *sim, const Entity *before) {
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

/* The fight moves her: the entity, which the camera and the world know, follows. */
static void duel_goes_on(Sim *sim) {
    const HerParts her = { &sim->gait.body, &sim->sword, &sim->sit, &sim->thrown, &sim->outfit };
    duel_step(&sim->duel, &sim->terrain, &her, &sim->bandits, SIM_DT_S);
    Entity *hero = &sim->world.ents[sim->hero_entity];
    const Vec3 was = hero->pos;
    entity_place(hero, duel_her_feet(&sim->duel, &sim->terrain));
    hero->prev = was;
    hero->grounded = true;
    bandits_step(&sim->bandits, &sim->terrain, sim->wind.mean_mps, SIM_DT_S);
    hero_cloth_step(&sim->outfit, &sim->gait.body, &sim->wind, &sim->terrain,
                    duel_cloth_s(&sim->duel, SIM_DT_S));
}

/* after the grass has been stepped: it bends it, tears it and blows its tops about */
static void world_answers_her(Sim *sim) {
    const WorldParts parts = { &sim->grass, &sim->clippings, &sim->terrain };
    fight_world_step(&sim->fight_world, &parts, &sim->duel.tale.sign, SIM_DT_S);
    sim->shock = sim->outfit.shock = sim->bandits.shock = sim->fight_world.ring;
}

static void stand_gait_still(Sim *sim) {
    sim->sit = (HeroSit){ 0 };
    sim->thrown = (ThrownKatana){ 0 };
    if (sim->hero_entity == SIM_NO_HERO) {
        sim->gait = (HeroGait){ 0 };
        sim->sword = (HeroSword){ 0 };
        sim->outfit = (HeroCloth){ 0 };
        return;
    }
    const HeroMotion motion = sim_hero_motion(sim);
    hero_gait_stand(&sim->gait, &motion, &(EntitySurroundings){ &sim->terrain, &sim->colliders });
    hero_sword_put_on(&sim->sword, &sim->gait.body);
    hero_cloth_dress(&sim->outfit, &sim->gait.body);
}

/* where the systems that work only around the hero do so; without one, the middle of the map */
static Vec2 activity_centre(const Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (Vec2){ (float)sim->terrain.posts_x * 0.5f, (float)sim->terrain.posts_y * 0.5f };
    }
    const Vec3 hero = sim->world.ents[sim->hero_entity].pos;
    return (Vec2){ hero.x, hero.y };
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

/* A pond is as warm as the days have been, not as the hour is. */
static void koi_live(Sim *sim) {
    const HeroMotion her = sim_hero_motion(sim);
    const KoiAround around = {
        .has_her = sim->hero_entity != SIM_NO_HERO,
        .her_m = { her.pos.x, her.pos.y },
        .her_mps = { her.vel.x, her.vel.y },
        .sky = &sim->sky,
        .bodies = &sim->bodies,
        .water_c = climate_on(sim->clock.day_of_year).temp_c + sim->atmosphere.warmer_c,
        .rain_mm_h = sim->rain.rate_mm_h,
    };
    koi_step(&sim->koi, &around, SIM_DT_S);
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
        .colliders = &sim->colliders,
    };
    fireflies_step(&sim->fireflies, &around, SIM_DT_S);
}
