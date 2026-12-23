#include "world.h"

#include <string.h>

#include "fnv.h"
#include "physics_constants.h"

#define STEP_DOWN_MAX_M 0.1f /* a grounded entity follows ground that drops this much in a step */
#define STEP_UP_MAX_M 0.1f   /* ... and steps onto what is no higher than this */
#define TOUCHING_M 1e-4f     /* overlaps smaller than this are contact */
#define NEAR_COLLIDERS_MAX 16
#define GO_AROUND_ROUNDS 4

typedef struct {
    const Terrain *terrain;
    const Colliders *colliders;
} EntityGround;

static void entity_step(Entity *e, const EntityGround *on, float dt_s);
static void entity_go_around(Entity *e, const Colliders *colliders);
static bool is_beside(const Entity *e, const Shape *s);
static float floor_under(const Entity *e, const EntityGround *on);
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

void world_step(World *w, const Terrain *terrain, const Colliders *colliders, float dt_s) {
    for (int32_t i = 0; i < w->nents; i++) {
        entity_step(&w->ents[i], &(EntityGround){ terrain, colliders }, dt_s);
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

static void entity_step(Entity *e, const EntityGround *on, float dt_s) {
    const Terrain *t = on->terrain;
    e->prev = e->pos;
    e->vel.z -= GRAVITY_MPS2 * dt_s;
    e->pos.x = clampf(e->pos.x + e->vel.x * dt_s, 0, t->last_x_m);
    e->pos.y = clampf(e->pos.y + e->vel.y * dt_s, 0, t->last_y_m);
    entity_go_around(e, on->colliders);
    float ground = floor_under(e, on);
    e->pos.z += e->vel.z * dt_s;
    bool follows_ground = e->grounded && e->pos.z - ground <= STEP_DOWN_MAX_M;
    e->grounded = e->pos.z <= ground || follows_ground;
    if (e->grounded) {
        e->pos.z = ground;
        e->vel.z = 0;
    }
}

/* Out of every collider she would stand in, straight away from its surface: what is left of the
 * step goes along it, and the velocity too. Between two that leave no room she stays where she
 * was. An entity moves less than its radius in a step, so it cannot jump over one. */
static void entity_go_around(Entity *e, const Colliders *colliders) {
    ColliderId near[NEAR_COLLIDERS_MAX];
    int32_t count = colliders_query_circle(colliders, (Vec2){ e->pos.x, e->pos.y }, e->radius_m,
                                           near, NEAR_COLLIDERS_MAX);
    bool inside = count > 0;
    for (int32_t round = 0; round < GO_AROUND_ROUNDS && inside; round++) {
        inside = false;
        for (int32_t i = 0; i < count; i++) {
            const Shape *s = &colliders_get(colliders, near[i])->shape;
            ShapeGap at = shape_footprint_gap(s, (Vec2){ e->pos.x, e->pos.y });
            float overlap_m = e->radius_m - at.gap_m;
            if (overlap_m <= TOUCHING_M || !is_beside(e, s)) {
                continue;
            }
            float into_mps = fminf(vec3_dot(e->vel, at.normal), 0);
            e->pos = vec3_add(e->pos, vec3_scale(at.normal, overlap_m));
            e->vel = vec3_sub(e->vel, vec3_scale(at.normal, into_mps));
            inside = true;
        }
    }
    if (inside) {
        e->pos = e->prev;
        e->vel.x = e->vel.y = 0;
    }
}

static float top_of(const Shape *s) {
    return s->z1 + (s->round_ends ? s->radius_m : 0);
}

/* not above her head and too high to step on */
static bool is_beside(const Entity *e, const Shape *s) {
    float bottom_m = s->z0 - (s->round_ends ? s->radius_m : 0);
    return top_of(s) > e->pos.z + STEP_UP_MAX_M && bottom_m < e->pos.z + e->height_m;
}

/* the terrain, or the top of a collider under her feet */
static float floor_under(const Entity *e, const EntityGround *on) {
    float floor_m = terrain_height(on->terrain, e->pos.x, e->pos.y);
    ColliderId near[NEAR_COLLIDERS_MAX];
    int32_t count = colliders_query_circle(on->colliders, (Vec2){ e->pos.x, e->pos.y }, e->radius_m,
                                           near, NEAR_COLLIDERS_MAX);
    for (int32_t i = 0; i < count; i++) {
        float top_m = top_of(&colliders_get(on->colliders, near[i])->shape);
        floor_m = top_m <= e->pos.z + STEP_UP_MAX_M ? fmaxf(floor_m, top_m) : floor_m;
    }
    return floor_m;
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
