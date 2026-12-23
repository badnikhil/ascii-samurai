#include "sim.h"

#include <math.h>
#include <string.h>

#include "fnv.h"
#include "grass_wind.h"
#include "physics_constants.h"
#include "rng.h"

#define HERO_MASS_KG 55.0f
#define HERO_RESTITUTION 0.1f /* flesh and cloth hardly throw a stone back; not measured */
#define HERO_FRICTION 0.5f

static GroundRect ground_extent_of(const Terrain *terrain);
static void hero_apply_input(Sim *sim, const Input *in);
static Input with_step_into_cut(const Sim *sim, const Input *in);
static void hero_apply_throw(Sim *sim, const Input *in);
static BodyId add_hero_body(Bodies *bodies, const Entity *hero);
static Vec3 hero_body_at(const Entity *hero, Vec3 feet);
static void hero_carry_body(Sim *sim);
static HeroMotion hero_motion(const Sim *sim);
static void stand_hero_still(Sim *sim);
static Vec2 activity_centre(const Sim *sim);

bool sim_init(Sim *sim, const SimConfig *config) {
    return sim_init_with_terrain(sim, config, SIM_TERRAIN_POSTS_X, SIM_TERRAIN_POSTS_Y);
}

/* Zeroed first, so that a system whose init fails can leave through sim_shutdown while the
 * systems after it are still untouched. */
bool sim_init_with_terrain(Sim *sim, const SimConfig *config, int32_t posts_x, int32_t posts_y) {
    memset(sim, 0, sizeof *sim);
    sim->seed = config->seed;
    sim->hero_entity = SIM_NO_HERO;
    sim->hero_pace = (HeroPace){ HERO_WALK_MPS, HERO_RUN_MPS };
    /*  0 terrain */
    bool island = config->ground == SIM_GROUND_ISLAND;
    if (!(island ? terrain_generate(&sim->terrain, config->seed)
                 : terrain_init(&sim->terrain, posts_x, posts_y))) {
        goto fail;
    }
    /*  1 clock and calendar */
    clock_init(&sim->clock);
    /*  2 sky */
    sim->sky = sky_light_at(&sim->clock);
    stars_init(&sim->stars, config->seed);
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    wind_init(&sim->wind, rng_stream_seed(config->seed, RNG_STREAM_WIND), activity_centre(sim),
              clock_calendar_day(&sim->clock));
    /*  5 agents decide */
    /*  6 bodies */
    world_init(&sim->world, config->seed);
    sim->hero_body = BODY_NONE;
    if (!colliders_init(&sim->colliders, COLLIDERS_DEFAULT_CAPACITY) ||
        !bodies_init(&sim->bodies,
                     &(BodiesConfig){ BODIES_DEFAULT_CAPACITY, AIR_DENSITY_KGM3, true })) {
        goto fail;
    }
    /*  7 hero body */
    /*  8 vegetation */
    if (!ground_init(&sim->ground, ground_extent_of(&sim->terrain), &sim->clock)) {
        goto fail;
    }
    if (!grass_init(&sim->grass, &sim->ground, rng_stream_seed(config->seed, RNG_STREAM_GRASS))) {
        goto fail;
    }
    /*  9 precipitation */
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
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
    /* 13 objects */
    /* 12 fire */
    /* 11 ground */
    /* 10 water */
    /*  9 precipitation */
    /*  8 vegetation */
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
    terrain_shutdown(&sim->terrain);
    memset(sim, 0, sizeof *sim);
}

void sim_set_hero(Sim *sim, int32_t entity) {
    bool is_entity = entity >= 0 && entity < sim->world.nents;
    sim->hero_entity = is_entity ? entity : SIM_NO_HERO;
    if (sim->hero_body != BODY_NONE) {
        bodies_remove(&sim->bodies, sim->hero_body);
    }
    sim->hero_body = is_entity ? add_hero_body(&sim->bodies, &sim->world.ents[entity]) : BODY_NONE;
    stand_hero_still(sim);
}

void sim_set_hero_pace(Sim *sim, HeroPace pace) {
    sim->hero_pace = pace;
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
    stand_hero_still(sim);
}

/* The order is the contract between systems: a system reads what ran earlier in the same step,
 * or the previous step's values of what runs later. The terrain (0) has no step. Camera follow
 * (16) is view state: the caller steps it after sim_step. */
void sim_step(Sim *sim, const Input *in) {
    /*  1 clock and calendar */
    clock_step(&sim->clock);
    /*  2 sky */
    sim->sky = sky_light_at(&sim->clock);
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    wind_step(&sim->wind, activity_centre(sim), clock_calendar_day(&sim->clock), SIM_DT_S);
    /*  5 agents decide */
    hero_apply_throw(sim, in); /* before the new step: with the speed she really has */
    hero_sword_step(&sim->sword, in, sim->gait.running, SIM_DT_S); /* she may step into a cut */
    const Input hers = with_step_into_cut(sim, in);
    hero_apply_input(sim, &hers);
    /*  6 bodies */
    world_step(&sim->world, &sim->terrain, &sim->colliders, SIM_DT_S);
    hero_carry_body(sim);
    SurfaceQuery grass = surface_uniform(&SURFACE_SHORT_GRASS);
    bodies_step(&sim->bodies, &(BodySurroundings){ &sim->terrain, &grass, &sim->colliders },
                SIM_DT_S);
    /*  7 hero body */
    if (sim->hero_entity != SIM_NO_HERO) {
        const HeroMotion motion = hero_motion(sim);
        sim->gait.stance = hero_sword_stance(&sim->sword);
        hero_gait_step(&sim->gait, &motion, &sim->terrain, SIM_DT_S);
        hero_sword_hold(&sim->sword, &sim->gait.body, &sim->terrain, SIM_DT_S);
    }
    /*  8 vegetation */
    ground_step(&sim->ground, activity_centre(sim), &sim->clock);
    grass_step_wind(&sim->grass, &sim->wind);
    grass_step(&sim->grass, SIM_DT_S);
    /*  9 precipitation */
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    /* 15 light sources */
}

void sim_set_calendar(Sim *sim, int32_t day_of_year, double day_s) {
    clock_set_calendar(&sim->clock, day_of_year, day_s);
    sim->sky = sky_light_at(&sim->clock);
}

uint32_t sim_hash(const Sim *sim) {
    const uint32_t parts[] = {
        sim->seed,
        /*  0 terrain */
        terrain_hash(&sim->terrain),
        /*  1 clock and calendar */
        clock_hash(&sim->clock),
        /*  2 sky: worked out from the clock and the seed alone */
        /*  3 atmosphere, clouds */
        /*  4 wind field */
        wind_hash(&sim->wind),
        /*  5 agents decide */
        (uint32_t)sim->hero_entity,
        fnv1a_bytes(FNV1A_OFFSET_BASIS, &sim->hero_pace, sizeof sim->hero_pace),
        /*  6 bodies */
        colliders_hash(&sim->colliders),
        world_hash(&sim->world),
        bodies_hash(&sim->bodies),
        (uint32_t)sim->hero_body,
        stones_hash(&sim->stones),
        /*  7 hero body */
        hero_gait_hash(&sim->gait),
        hero_sword_hash(&sim->sword),
        /*  8 vegetation */
        ground_hash(&sim->ground),
        grass_hash(&sim->grass),
        /*  9 precipitation */
        /* 10 water */
        /* 11 ground */
        /* 12 fire */
        /* 13 objects */
        /* 14 particles */
        /* 15 light sources */
    };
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

/* a metre per post, from the world origin, rounded up to whole tiles */
static GroundRect ground_extent_of(const Terrain *terrain) {
    const int32_t tiles_x = (int32_t)ceilf((float)terrain->posts_x * GROUND_TILES_PER_M);
    const int32_t tiles_y = (int32_t)ceilf((float)terrain->posts_y * GROUND_TILES_PER_M);
    return (GroundRect){ 0, 0, tiles_x * GROUND_TILE_CELLS, tiles_y * GROUND_TILE_CELLS };
}

static void hero_apply_input(Sim *sim, const Input *in) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *hero = &sim->world.ents[sim->hero_entity];
    const HeroPace pace = sim->hero_pace;
    entity_set_walk(hero, in->move, in->held[ACT_RUN] ? pace.run_mps : pace.walk_mps);
    entity_stop_at_edge(hero, &sim->terrain);
    if (in->pressed[ACT_JUMP]) {
        entity_jump(hero);
    }
}

/* a cut from standing comes with half a step forward */
static Input with_step_into_cut(const Sim *sim, const Input *in) {
    Input hers = *in;
    const float share = hero_sword_step_forward(&sim->sword);
    const bool stands = vec2_len(in->move) == 0 && !sim->gait.airborne;
    if (share > 0 && stands) {
        const float facing_rad = sim->gait.facing_rad;
        hers.move = (Vec2){ share * cosf(facing_rad), share * sinf(facing_rad) };
        hers.held[ACT_RUN] = false; /* half a pace, whatever key is held */
    }
    return hers;
}

/* the stone leaves the hand when the key is let go */
static void hero_apply_throw(Sim *sim, const Input *in) {
    if (sim->hero_entity != SIM_NO_HERO && in->released[ACT_THROW]) {
        StoneThrow how = { &sim->world.ents[sim->hero_entity], in->aim, in->throw_charge_s };
        stones_throw(&sim->stones, &how, &sim->bodies, &sim->colliders);
    }
}

/* BODY_NONE for an entity that is no upright capsule, wider than it is tall: then she meets none */
static BodyId add_hero_body(Bodies *bodies, const Entity *hero) {
    BodySpawn body = { .pos = hero_body_at(hero, hero->pos),
                       .radius_m = hero->radius_m,
                       .height_m = hero->height_m,
                       .mass_kg = HERO_MASS_KG,
                       .restitution = HERO_RESTITUTION,
                       .friction = HERO_FRICTION,
                       .kinematic = true };
    return bodies_add(bodies, &body);
}

static Vec3 hero_body_at(const Entity *hero, Vec3 feet) {
    return (Vec3){ feet.x, feet.y, feet.z + hero->radius_m };
}

static void hero_carry_body(Sim *sim) {
    if (sim->hero_body != BODY_NONE) {
        const Entity *hero = &sim->world.ents[sim->hero_entity];
        bodies_carry(&sim->bodies, sim->hero_body, hero_body_at(hero, hero->prev),
                     hero_body_at(hero, hero->pos), SIM_DT_S);
    }
}

/* All her body knows of whatever moves her. She faces the way she goes, and stays so when she
 * stops. */
static HeroMotion hero_motion(const Sim *sim) {
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    const bool goes = vec2_len((Vec2){ hero->vel.x, hero->vel.y }) > HERO_STILL_MPS;
    return (HeroMotion){ .pos = hero->pos,
                         .vel = hero->vel,
                         .facing_rad =
                             goes ? atan2f(hero->vel.y, hero->vel.x) : sim->gait.facing_rad,
                         .grounded = hero->grounded };
}

static void stand_hero_still(Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        sim->gait = (HeroGait){ 0 };
        sim->sword = (HeroSword){ 0 };
        return;
    }
    const HeroMotion motion = hero_motion(sim);
    hero_gait_stand(&sim->gait, &motion, &sim->terrain);
    hero_sword_put_on(&sim->sword, &sim->gait.body);
}

/* where the systems that work only around the hero do so; without one, the middle of the map */
static Vec2 activity_centre(const Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (Vec2){ (float)sim->terrain.posts_x * 0.5f, (float)sim->terrain.posts_y * 0.5f };
    }
    const Vec3 hero = sim->world.ents[sim->hero_entity].pos;
    return (Vec2){ hero.x, hero.y };
}
