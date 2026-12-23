#include "sim.h"

#include <math.h>
#include <string.h>

#include "fnv.h"

#define HERO_WALK_MPS 3.0f
#define HERO_RUN_MPS 6.0f
#define HERO_WADE_DEPTH_M 1.1f /* chest deep: she goes no further into the sea */

static GroundRect ground_extent_of(const Terrain *terrain);
static void hero_apply_input(World *world, const Terrain *t, int32_t hero_entity, const Input *in);
static bool too_deep(const Terrain *t, float x_m, float y_m);
static void hero_apply_throw(Stones *stones, const World *world, int32_t hero_entity,
                             const Input *in);
static Vec2 ground_focus(const Sim *sim);

bool sim_init(Sim *sim, const SimConfig *config) {
    return sim_init_with_terrain(sim, config, SIM_TERRAIN_POSTS_X, SIM_TERRAIN_POSTS_Y);
}

/* Zeroed first, so that a system whose init fails can leave through sim_shutdown while the
 * systems after it are still untouched. */
bool sim_init_with_terrain(Sim *sim, const SimConfig *config, int32_t posts_x, int32_t posts_y) {
    memset(sim, 0, sizeof *sim);
    sim->seed = config->seed;
    /*  0 terrain */
    bool island = config->ground == SIM_GROUND_ISLAND;
    if (!(island ? terrain_generate(&sim->terrain, config->seed)
                 : terrain_init(&sim->terrain, posts_x, posts_y))) {
        goto fail;
    }
    /*  1 clock and calendar */
    clock_init(&sim->clock);
    /*  2 sky */
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    /*  5 agents decide */
    sim->hero_entity = SIM_NO_HERO;
    /*  6 bodies */
    world_init(&sim->world, config->seed);
    if (!stones_init(&sim->stones)) {
        goto fail;
    }
    /*  7 hero body */
    /*  8 vegetation */
    if (!ground_init(&sim->ground, ground_extent_of(&sim->terrain), &sim->clock)) {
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
    ground_shutdown(&sim->ground);
    /*  7 hero body */
    /*  6 bodies */
    stones_shutdown(&sim->stones);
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
}

/* The order is the contract between systems: a system reads what ran earlier in the same step,
 * or the previous step's values of what runs later. The terrain (0) has no step. Camera follow
 * (16) is view state: the caller steps it after sim_step. */
void sim_step(Sim *sim, const Input *in) {
    /*  1 clock and calendar */
    clock_step(&sim->clock);
    /*  2 sky */
    /*  3 atmosphere, clouds */
    /*  4 wind field */
    /*  5 agents decide */
    hero_apply_input(&sim->world, &sim->terrain, sim->hero_entity, in);
    hero_apply_throw(&sim->stones, &sim->world, sim->hero_entity, in);
    /*  6 bodies */
    world_step(&sim->world, &sim->terrain, SIM_DT_S);
    stones_step(&sim->stones, &sim->terrain, SIM_DT_S);
    /*  7 hero body */
    /*  8 vegetation */
    ground_step(&sim->ground, ground_focus(sim), &sim->clock);
    /*  9 precipitation */
    /* 10 water */
    /* 11 ground */
    /* 12 fire */
    /* 13 objects */
    /* 14 particles */
    /* 15 light sources */
}

uint32_t sim_hash(const Sim *sim) {
    const uint32_t parts[] = {
        sim->seed,
        /*  0 terrain */
        terrain_hash(&sim->terrain),
        /*  1 clock and calendar */
        clock_hash(&sim->clock),
        /*  2 sky */
        /*  3 atmosphere, clouds */
        /*  4 wind field */
        /*  5 agents decide */
        (uint32_t)sim->hero_entity,
        /*  6 bodies */
        world_hash(&sim->world),
        stones_hash(&sim->stones),
        /*  7 hero body */
        /*  8 vegetation */
        ground_hash(&sim->ground),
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

/* a metre per post, from the world origin, rounded up to whole tiles */
static GroundRect ground_extent_of(const Terrain *terrain) {
    const int32_t tiles_x = (int32_t)ceilf((float)terrain->posts_x * GROUND_TILES_PER_M);
    const int32_t tiles_y = (int32_t)ceilf((float)terrain->posts_y * GROUND_TILES_PER_M);
    return (GroundRect){ 0, 0, tiles_x * GROUND_TILE_CELLS, tiles_y * GROUND_TILE_CELLS };
}

static void hero_apply_input(World *world, const Terrain *t, int32_t hero_entity, const Input *in) {
    if (hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *hero = &world->ents[hero_entity];
    entity_set_walk(hero, in->move, in->held[ACT_RUN] ? HERO_RUN_MPS : HERO_WALK_MPS);
    /* each axis by itself, so she slides along the deep water instead of sticking to it */
    if (too_deep(t, hero->pos.x + hero->vel.x * SIM_DT_S, hero->pos.y)) {
        hero->vel.x = 0;
    }
    if (too_deep(t, hero->pos.x + hero->vel.x * SIM_DT_S, hero->pos.y + hero->vel.y * SIM_DT_S)) {
        hero->vel.y = 0;
    }
    if (in->pressed[ACT_JUMP]) {
        entity_jump(hero);
    }
}

static bool too_deep(const Terrain *t, float x_m, float y_m) {
    return terrain_height(t, x_m, y_m) < t->sea_level_m - HERO_WADE_DEPTH_M;
}

/* the stone leaves the hand when the key is let go */
static void hero_apply_throw(Stones *stones, const World *world, int32_t hero_entity,
                             const Input *in) {
    if (hero_entity != SIM_NO_HERO && in->released[ACT_THROW]) {
        stones_throw(stones, &world->ents[hero_entity], in->aim, in->throw_charge_s);
    }
}

/* the ground around the hero is awake; without one, the middle of the map */
static Vec2 ground_focus(const Sim *sim) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return (Vec2){ (float)sim->terrain.posts_x * 0.5f, (float)sim->terrain.posts_y * 0.5f };
    }
    const Vec3 hero = sim->world.ents[sim->hero_entity].pos;
    return (Vec2){ hero.x, hero.y };
}
