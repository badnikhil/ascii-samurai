#include "world.h"

#include <string.h>

#define HILL_CENTRE_X_M 64.0f
#define HILL_CENTRE_Y_M 64.0f
#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f

static void terrain_init_hill(Terrain *t);
static void entity_step(Entity *e, const Terrain *t, float dt_s);

void world_init(World *w, uint32_t seed) {
    memset(w, 0, sizeof *w);
    rng_seed(&w->rng, seed);
    terrain_init_hill(&w->terrain);
}

int32_t world_add_entity(World *w, Vec3 pos, float radius_m, float height_m) {
    if (w->nents >= MAX_ENTITIES) {
        return -1;
    }
    w->ents[w->nents] =
        (Entity){ .pos = pos, .prev = pos, .radius_m = radius_m, .height_m = height_m };
    return w->nents++;
}

void world_step(World *w, float dt_s) {
    for (int32_t i = 0; i < w->nents; i++) {
        entity_step(&w->ents[i], &w->terrain, dt_s);
    }
    w->step++;
}

void entity_set_walk(Entity *e, Vec2 direction, float speed_mps) {
    float len = sqrtf(direction.x * direction.x + direction.y * direction.y);
    if (len > 1.0f) {
        direction.x /= len;
        direction.y /= len;
    }
    e->vel.x = direction.x * speed_mps;
    e->vel.y = direction.y * speed_mps;
}

void entity_jump(Entity *e) {
    if (e->grounded) {
        e->vel.z = JUMP_MPS;
        e->grounded = false;
    }
}

static void terrain_init_hill(Terrain *t) {
    float two_sigma_sq = 2 * HILL_RADIUS_M * HILL_RADIUS_M;
    t->min_height_m = HILL_HEIGHT_M;
    t->max_height_m = 0;
    for (int32_t y = 0; y < TERRAIN_H; y++) {
        for (int32_t x = 0; x < TERRAIN_W; x++) {
            float dx = (float)x - HILL_CENTRE_X_M, dy = (float)y - HILL_CENTRE_Y_M;
            float height = HILL_HEIGHT_M * expf(-(dx * dx + dy * dy) / two_sigma_sq);
            t->height[x + y * TERRAIN_W] = height;
            t->min_height_m = fminf(t->min_height_m, height);
            t->max_height_m = fmaxf(t->max_height_m, height);
        }
    }
}

static void entity_step(Entity *e, const Terrain *t, float dt_s) {
    e->prev = e->pos;
    e->vel.z -= GRAVITY_MPS2 * dt_s;
    e->pos.x = clampf(e->pos.x + e->vel.x * dt_s, 0, TERRAIN_LAST_X);
    e->pos.y = clampf(e->pos.y + e->vel.y * dt_s, 0, TERRAIN_LAST_Y);
    e->pos.z += e->vel.z * dt_s;
    float ground = terrain_height(t, e->pos.x, e->pos.y);
    if (e->pos.z <= ground) {
        e->pos.z = ground;
        e->vel.z = 0;
        e->grounded = true;
    }
}
