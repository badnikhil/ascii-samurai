#include "world.h"

#include <string.h>

#include "fnv.h"
#include "physics_constants.h"

#define STEP_DOWN_MAX_M 0.1f /* a grounded entity follows ground that drops this much in a step */

static void entity_step(Entity *e, const Terrain *t, float dt_s);
static uint32_t entity_hash(uint32_t hash, const Entity *e);

void world_init(World *w, uint32_t seed) {
    memset(w, 0, sizeof *w);
    rng_seed(&w->rng, rng_stream_seed(seed, RNG_STREAM_WORLD));
}

int32_t world_add_entity(World *w, Vec3 pos, float radius_m, float height_m) {
    if (w->nents >= MAX_ENTITIES) {
        return -1;
    }
    w->ents[w->nents] =
        (Entity){ .pos = pos, .prev = pos, .radius_m = radius_m, .height_m = height_m };
    return w->nents++;
}

void world_step(World *w, const Terrain *terrain, float dt_s) {
    for (int32_t i = 0; i < w->nents; i++) {
        entity_step(&w->ents[i], terrain, dt_s);
    }
    w->step++;
}

uint32_t world_hash(const World *w) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &w->nents, sizeof w->nents);
    for (int32_t i = 0; i < w->nents; i++) {
        hash = entity_hash(hash, &w->ents[i]);
    }
    hash = fnv1a_bytes(hash, &w->rng.state, sizeof w->rng.state);
    return fnv1a_bytes(hash, &w->step, sizeof w->step);
}

void entity_set_walk(Entity *e, Vec2 direction, float speed_mps) {
    if (vec2_dot(direction, direction) > 1.0f) {
        direction = vec2_norm(direction);
    }
    e->vel.x = direction.x * speed_mps;
    e->vel.y = direction.y * speed_mps;
}

void entity_stop_at_edge(Entity *e, const Terrain *terrain) {
    if ((e->pos.x <= 0 && e->vel.x < 0) || (e->pos.x >= terrain->last_x_m && e->vel.x > 0)) {
        e->vel.x = 0;
    }
    if ((e->pos.y <= 0 && e->vel.y < 0) || (e->pos.y >= terrain->last_y_m && e->vel.y > 0)) {
        e->vel.y = 0;
    }
}

void entity_jump(Entity *e) {
    if (e->grounded) {
        e->vel.z = JUMP_MPS;
        e->grounded = false;
    }
}

void entity_place(Entity *e, Vec3 feet) {
    e->pos = feet;
    e->prev = feet;
    e->vel = (Vec3){ 0 };
}

static void entity_step(Entity *e, const Terrain *t, float dt_s) {
    e->prev = e->pos;
    e->vel.z -= GRAVITY_MPS2 * dt_s;
    e->pos.x = clampf(e->pos.x + e->vel.x * dt_s, 0, t->last_x_m);
    e->pos.y = clampf(e->pos.y + e->vel.y * dt_s, 0, t->last_y_m);
    e->pos.z += e->vel.z * dt_s;
    float ground = terrain_height(t, e->pos.x, e->pos.y);
    bool follows_ground = e->grounded && e->pos.z - ground <= STEP_DOWN_MAX_M;
    e->grounded = e->pos.z <= ground || follows_ground;
    if (e->grounded) {
        e->pos.z = ground;
        e->vel.z = 0;
    }
}

/* field by field: the bytes after `grounded` are padding */
static uint32_t entity_hash(uint32_t hash, const Entity *e) {
    hash = fnv1a_bytes(hash, &e->pos, sizeof e->pos);
    hash = fnv1a_bytes(hash, &e->prev, sizeof e->prev);
    hash = fnv1a_bytes(hash, &e->vel, sizeof e->vel);
    hash = fnv1a_bytes(hash, &e->radius_m, sizeof e->radius_m);
    hash = fnv1a_bytes(hash, &e->height_m, sizeof e->height_m);
    return fnv1a_bytes(hash, &e->grounded, sizeof e->grounded);
}
