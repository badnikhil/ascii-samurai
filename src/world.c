#include "world.h"

#include <string.h>

#include "fnv.h"
#include "physics_constants.h"

#define STEP_DOWN_MAX_M 0.1f /* a grounded entity follows ground that drops this much in a step */
#define STEP_UP_MAX_M 0.1f   /* ... and steps onto what is no higher than this */
#define HEAD_SLACK_M 1e-3f   /* a head this far in a ceiling is still under it */
#define TOUCHING_M 1e-4f     /* overlaps smaller than this are contact */
#define ELBOW_ROOM_M 1e-3f   /* what is left of an overlap after the rounds, at most */
#define NEAR_COLLIDERS_MAX 16
#define GO_AROUND_ROUNDS 4
#define WAY_ROUNDS 6 /* between posts and deep water */
#define WAY_SLACK 1e-3f
#define WADE_TOLERANCE_M 2e-5f  /* more and she trembles along the shore, by this over the slope */
#define WADE_MIN_SLOPE_SQ 1e-6f /* level ground: no way back to follow */

typedef struct { /* above and below her where she stands */
    float floor_m, ceiling_m;
    bool is_taken; /* something stands there already */
} Room;

static void entity_move_sideways(Entity *e, const EntitySurroundings *around, float dt_s);
static void limit_to_a_radius(Entity *e, float dt_s);
static bool entity_wade_back(Entity *e, const Terrain *terrain);
static bool has_room(const Entity *e, const EntitySurroundings *around);
static bool is_inside_something(const Entity *e, const EntitySurroundings *around);
static bool is_beside(const Entity *e, const Shape *s);
static Room room_for(const Entity *e, const EntitySurroundings *around);
static uint32_t entity_hash(uint32_t hash, const Entity *e);

void world_init(World *w, uint32_t seed) {
    memset(w, 0, sizeof *w);
    rng_seed(&w->rng, rng_stream_seed(seed, RNG_STREAM_WORLD));
}

int32_t world_add_entity(World *w, Vec3 pos, float radius_m, float height_m) {
    if (w->nents >= MAX_ENTITIES) {
        return -1;
    }
    w->ents[w->nents] = (Entity){ .pos = pos,
                                  .prev = pos,
                                  .radius_m = radius_m,
                                  .height_m = height_m,
                                  .wade_depth_m = ENTITY_WADE_DEPTH_M };
    return w->nents++;
}

void world_step(World *w, const Terrain *terrain, const Colliders *colliders, float dt_s) {
    for (int32_t i = 0; i < w->nents; i++) {
        entity_step(&w->ents[i], &(EntitySurroundings){ terrain, colliders }, dt_s);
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

void entity_step(Entity *e, const EntitySurroundings *around, float dt_s) {
    e->prev = e->pos;
    e->vel.z -= GRAVITY_MPS2 * dt_s;
    entity_move_sideways(e, around, dt_s);
    Room room = room_for(e, around);
    e->pos.z += e->vel.z * dt_s;
    if (e->pos.z + e->height_m > room.ceiling_m) {
        e->pos.z = room.ceiling_m - e->height_m;
        e->vel.z = fminf(e->vel.z, 0);
    }
    bool follows_ground = e->grounded && e->pos.z - room.floor_m <= STEP_DOWN_MAX_M;
    e->grounded = e->pos.z <= room.floor_m || follows_ground;
    if (e->grounded) {
        e->pos.z = room.floor_m;
        e->vel.z = 0;
    }
}

/* Around what stands there and back out of water that is too deep, in turn until neither moves her:
 * so she slides along both. Both push her straight off the edge, so the way can come out longer
 * than she walks; then she goes only as much of it as she walks, and the next step does the rest.
 * Off the map, in something else, or under a roof that is too low, she stays where she was. */
static void entity_move_sideways(Entity *e, const EntitySurroundings *around, float dt_s) {
    const Terrain *t = around->terrain;
    limit_to_a_radius(e, dt_s);
    e->pos.x = clampf(e->pos.x + e->vel.x * dt_s, 0, t->last_x_m);
    e->pos.y = clampf(e->pos.y + e->vel.y * dt_s, 0, t->last_y_m);
    const float walks_m = hypotf(e->vel.x, e->vel.y) * dt_s;
    bool goes_back = true, went_back = false;
    for (int32_t round = 0; round < WAY_ROUNDS && goes_back; round++) {
        entity_go_around(e, around->colliders);
        goes_back = entity_wade_back(e, t);
        went_back = went_back || goes_back;
    }
    Vec2 way = { e->pos.x - e->prev.x, e->pos.y - e->prev.y };
    const float way_m = vec2_len(way);
    const bool is_too_long =
        way_m > walks_m * (1 + WAY_SLACK) + TOUCHING_M && !is_inside_something(e, around);
    if (is_too_long) {
        way = vec2_scale(way, walks_m / way_m);
        e->pos.x = e->prev.x + way.x;
        e->pos.y = e->prev.y + way.y;
    }
    if (went_back || is_too_long) {
        e->vel.x = way.x / dt_s;
        e->vel.y = way.y / dt_s;
    }
    if (!has_room(e, around)) {
        e->pos.x = e->prev.x;
        e->pos.y = e->prev.y;
        e->vel.x = e->vel.y = 0;
    }
}

/* the farthest entity_go_around can be sure of */
static void limit_to_a_radius(Entity *e, float dt_s) {
    const float speed_mps = hypotf(e->vel.x, e->vel.y), most_mps = e->radius_m / dt_s;
    if (speed_mps > most_mps) {
        e->vel.x *= most_mps / speed_mps;
        e->vel.y *= most_mps / speed_mps;
    }
}

/* Straight up the bed to where the water is not too deep; true when it was. More than once, because
 * the bed is not quite a plane. */
static bool entity_wade_back(Entity *e, const Terrain *terrain) {
    TerrainSample bed = terrain_sample(terrain, e->pos.x, e->pos.y);
    float missing_m = terrain->sea_level_m - e->wade_depth_m - (float)bed.height_m;
    if (missing_m <= WADE_TOLERANCE_M) {
        return false;
    }
    float slope_sq = bed.slope_x * bed.slope_x + bed.slope_y * bed.slope_y;
    float uphill = missing_m / fmaxf(slope_sq, WADE_MIN_SLOPE_SQ);
    e->pos.x += bed.slope_x * uphill;
    e->pos.y += bed.slope_y * uphill;
    return true;
}

static bool has_room(const Entity *e, const EntitySurroundings *around) {
    const Terrain *t = around->terrain;
    bool on_map =
        e->pos.x >= 0 && e->pos.x <= t->last_x_m && e->pos.y >= 0 && e->pos.y <= t->last_y_m;
    Room room = room_for(e, around);
    return on_map && !room.is_taken && room.ceiling_m - room.floor_m >= e->height_m - HEAD_SLACK_M;
}

/* where she stood before the step: then something was put on her, and any way out is right */
static bool is_inside_something(const Entity *e, const EntitySurroundings *around) {
    Entity before = *e;
    before.pos = e->prev;
    return room_for(&before, around).is_taken;
}

void entity_go_around(Entity *e, const Colliders *colliders) {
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
}

static float top_of(const Shape *s) {
    return s->z1 + (s->round_ends ? s->radius_m : 0);
}

static float underside_of(const Shape *s) {
    return s->z0 - (s->round_ends ? s->radius_m : 0);
}

/* not over her head and too high to step on */
static bool is_beside(const Entity *e, const Shape *s) {
    return top_of(s) > e->pos.z + STEP_UP_MAX_M &&
           underside_of(s) < e->pos.z + e->height_m - HEAD_SLACK_M;
}

/* The floor is the terrain or the top of a collider under her feet, the ceiling the lowest
 * underside over her head. */
static Room room_for(const Entity *e, const EntitySurroundings *around) {
    Room room = { terrain_height(around->terrain, e->pos.x, e->pos.y), INFINITY, false };
    ColliderId near[NEAR_COLLIDERS_MAX];
    int32_t count = colliders_query_circle(around->colliders, (Vec2){ e->pos.x, e->pos.y },
                                           e->radius_m, near, NEAR_COLLIDERS_MAX);
    for (int32_t i = 0; i < count; i++) {
        const Shape *s = &colliders_get(around->colliders, near[i])->shape;
        if (is_beside(e, s)) {
            ShapeGap at = shape_footprint_gap(s, (Vec2){ e->pos.x, e->pos.y });
            room.is_taken = room.is_taken || e->radius_m - at.gap_m > ELBOW_ROOM_M;
            continue;
        }
        if (top_of(s) <= e->pos.z + STEP_UP_MAX_M) {
            room.floor_m = fmaxf(room.floor_m, top_of(s));
        } else {
            room.ceiling_m = fminf(room.ceiling_m, underside_of(s));
        }
    }
    return room;
}

/* field by field: the bytes after `grounded` are padding */
static uint32_t entity_hash(uint32_t hash, const Entity *e) {
    hash = fnv1a_bytes(hash, &e->pos, sizeof e->pos);
    hash = fnv1a_bytes(hash, &e->prev, sizeof e->prev);
    hash = fnv1a_bytes(hash, &e->vel, sizeof e->vel);
    hash = fnv1a_bytes(hash, &e->radius_m, sizeof e->radius_m);
    hash = fnv1a_bytes(hash, &e->height_m, sizeof e->height_m);
    hash = fnv1a_bytes(hash, &e->wade_depth_m, sizeof e->wade_depth_m);
    return fnv1a_bytes(hash, &e->grounded, sizeof e->grounded);
}
