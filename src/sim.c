#include "sim.h"

#include <string.h>

#include "fnv.h"

#define HERO_WALK_MPS 3.0f
#define HERO_RUN_MPS 6.0f

static void hero_apply_input(World *world, int32_t hero_entity, const Input *in);

bool sim_init(Sim *sim, const SimConfig *config) {
    return sim_init_with_terrain(sim, config, SIM_TERRAIN_POSTS_X, SIM_TERRAIN_POSTS_Y);
}

/* Zeroed first, so that a system whose init fails can leave through sim_shutdown while the
 * systems after it are still untouched. */
bool sim_init_with_terrain(Sim *sim, const SimConfig *config, int32_t posts_x, int32_t posts_y) {
    memset(sim, 0, sizeof *sim);
    sim->seed = config->seed;
    if (!terrain_init(&sim->terrain, posts_x, posts_y)) {
        goto fail;
    }
    clock_init(&sim->clock);
    sim->hero_entity = SIM_NO_HERO;
    world_init(&sim->world, &sim->terrain, config->seed);
    return true;
fail:
    sim_shutdown(sim);
    return false;
}

/* The init order backwards, then zeroed: a second shutdown finds nothing to free. */
void sim_shutdown(Sim *sim) {
    terrain_shutdown(&sim->terrain);
    memset(sim, 0, sizeof *sim);
}

void sim_set_hero(Sim *sim, int32_t entity) {
    bool is_entity = entity >= 0 && entity < sim->world.nents;
    sim->hero_entity = is_entity ? entity : SIM_NO_HERO;
}

/* The order is the contract between systems: a system reads what ran earlier in the same step,
 * or the previous step's values of what runs later. Camera follow comes after slot 15 but is
 * view state: the caller steps it after sim_step. */
void sim_step(Sim *sim, const Input *in) {
    clock_step(&sim->clock);
    hero_apply_input(&sim->world, sim->hero_entity, in);
    world_step(&sim->world, SIM_DT_S);
}

uint32_t sim_hash(const Sim *sim) {
    const uint32_t parts[] = {
        sim->seed,
        terrain_hash(&sim->terrain),
        clock_hash(&sim->clock),
        (uint32_t)sim->hero_entity,
        world_hash(&sim->world),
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

static void hero_apply_input(World *world, int32_t hero_entity, const Input *in) {
    if (hero_entity == SIM_NO_HERO) {
        return;
    }
    Entity *hero = &world->ents[hero_entity];
    entity_set_walk(hero, in->move, in->run ? HERO_RUN_MPS : HERO_WALK_MPS);
    if (in->pressed[ACT_PRIMARY]) {
        entity_jump(hero);
    }
}
