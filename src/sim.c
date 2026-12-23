#include "sim.h"

#include <string.h>

#include "fnv.h"

#define HERO_WALK_MPS 3.0f
#define HERO_RUN_MPS 6.0f

static void hero_apply_input(World *world, int32_t hero_entity, const Input *in);

/* Zeroed first, so that a system whose init fails can leave through sim_shutdown while the
 * systems after it are still untouched. */
bool sim_init(Sim *sim, uint32_t seed) {
    memset(sim, 0, sizeof *sim);
    sim->seed = seed;
    sim->hero_entity = SIM_NO_HERO;
    clock_init(&sim->clock);
    if (!terrain_init(&sim->terrain, SIM_TERRAIN_POSTS_X, SIM_TERRAIN_POSTS_Y)) {
        goto fail;
    }
    world_init(&sim->world, &sim->terrain, seed);
    return true;
fail:
    sim_shutdown(sim);
    return false;
}

/* Reverse init order, then zeroed: a second shutdown finds nothing to free. */
void sim_shutdown(Sim *sim) {
    terrain_shutdown(&sim->terrain);
    memset(sim, 0, sizeof *sim);
}

void sim_set_hero(Sim *sim, int32_t entity) {
    bool is_entity = entity >= 0 && entity < sim->world.nents;
    sim->hero_entity = is_entity ? entity : SIM_NO_HERO;
}

/* The order is the contract between systems: a system reads what ran earlier in the same step,
 * or the previous step's values of what runs later. The slots, in order; a system's line goes in
 * its slot:
 *    1 clock and calendar    2 sky            3 atmosphere, clouds    4 wind field
 *    5 agents decide         6 bodies         7 hero body             8 vegetation
 *    9 precipitation        10 water         11 ground               12 fire
 *   13 objects              14 particles     15 light sources
 * Camera follow (16) is view state: the caller steps it after sim_step. */
void sim_step(Sim *sim, const Input *in) {
    clock_step(&sim->clock);                             /*  1 */
    hero_apply_input(&sim->world, sim->hero_entity, in); /*  5 */
    world_step(&sim->world, SIM_DT_S);                   /*  6 */
}

/* One entry per system, in step order. */
uint32_t sim_hash(const Sim *sim) {
    const uint32_t parts[] = {
        sim->seed,
        (uint32_t)sim->hero_entity,
        clock_hash(&sim->clock),
        terrain_hash(&sim->terrain),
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
