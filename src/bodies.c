#include "bodies.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define SOLID_SPHERE_ROLL_FACTOR 2.5f /* m r^2 / I with I = 2/5 m r^2 */

static bool allocate_arrays(Bodies *b);
static bool spawn_is_physical(const BodySpawn *spawn);
static void write_spawn(Bodies *b, BodyId id, const BodySpawn *spawn);
static void wake(Bodies *b, BodyId id);

bool bodies_init(Bodies *b, const BodiesConfig *config) {
    assert(b && config);
    *b = (Bodies){ .capacity = config->capacity, .air_density_kgm3 = config->air_density_kgm3 };
    if (config->capacity <= 0 || !allocate_arrays(b)) {
        fprintf(stderr, "bodies: cannot allocate a pool of %d bodies\n", config->capacity);
        b->capacity = 0;
        return false;
    }
    return true;
}

void bodies_shutdown(Bodies *b) {
    assert(b);
    free(b->storage);
    *b = (Bodies){ 0 };
}

BodySpawn body_spawn_sphere(Vec3 pos, float radius_m, float mass_kg) {
    const float pi = 3.14159265f;
    return (BodySpawn){ .pos = pos,
                        .radius_m = radius_m,
                        .mass_kg = mass_kg,
                        .restitution = 1.0f,
                        .friction = 1.0f,
                        .drag_area_m2 = SPHERE_DRAG_COEFFICIENT * pi * radius_m * radius_m,
                        .kind = BODY_KIND_STONE,
                        .owner = BODY_NONE };
}

BodyId bodies_add(Bodies *b, const BodySpawn *spawn) {
    assert(b && spawn);
    if (!spawn_is_physical(spawn)) {
        return BODY_NONE;
    }
    if (b->count == b->capacity) {
        b->dropped_adds++;
        return BODY_NONE;
    }
    BodyId id = b->free_count > 0 ? b->free_slots[--b->free_count] : b->slot_end++;
    write_spawn(b, id, spawn);
    b->awake[b->awake_count++] = id;
    b->count++;
    return id;
}

void bodies_remove(Bodies *b, BodyId id) {
    assert(b && id >= 0 && id < b->slot_end && (b->flags[id] & BODY_ALIVE));
    int32_t kept = 0;
    for (int32_t k = 0; k < b->awake_count; k++) {
        if (b->awake[k] != id) {
            b->awake[kept++] = b->awake[k];
        }
    }
    b->awake_count = kept;
    b->flags[id] = 0;
    b->free_slots[b->free_count++] = id;
    b->count--;
}

void bodies_apply_impulse(Bodies *b, BodyId id, Vec3 impulse_ns) {
    assert(b && (b->flags[id] & BODY_ALIVE));
    if (b->flags[id] & BODY_KINEMATIC) {
        return;
    }
    float per_kg = 1 / b->mass_kg[id];
    b->vel_x[id] += impulse_ns.x * per_kg;
    b->vel_y[id] += impulse_ns.y * per_kg;
    b->vel_z[id] += impulse_ns.z * per_kg;
    wake(b, id);
}

void bodies_set_velocity(Bodies *b, BodyId id, Vec3 vel_mps) {
    assert(b && (b->flags[id] & BODY_ALIVE));
    b->vel_x[id] = vel_mps.x;
    b->vel_y[id] = vel_mps.y;
    b->vel_z[id] = vel_mps.z;
    wake(b, id);
}

Vec3 bodies_pos_at(const Bodies *b, BodyId id, float alpha) {
    Vec3 prev = { b->prev_x[id], b->prev_y[id], b->prev_z[id] };
    Vec3 pos = { b->pos_x[id], b->pos_y[id], b->pos_z[id] };
    return vec3_lerp(prev, pos, alpha);
}

uint32_t bodies_hash(const Bodies *b) {
    uint32_t hash = FNV1A_OFFSET_BASIS;
    for (BodyId id = 0; id < b->slot_end; id++) {
        if (!(b->flags[id] & BODY_ALIVE)) {
            continue;
        }
        float state[] = {
            b->pos_x[id], b->pos_y[id],  b->pos_z[id],  b->vel_x[id],  b->vel_y[id],
            b->vel_z[id], b->spin_x[id], b->spin_y[id], b->spin_z[id], b->still_s[id]
        };
        hash = fnv1a_bytes(hash, &id, sizeof id);
        hash = fnv1a_bytes(hash, state, sizeof state);
        hash = fnv1a_bytes(hash, &b->flags[id], sizeof b->flags[id]);
    }
    return hash;
}

/* one block, carved into the arrays: floats, then ints, then bytes, so each
 * kind is aligned */
static bool allocate_arrays(Bodies *b) {
    float **floats[] = { &b->pos_x,    &b->pos_y,      &b->pos_z,       &b->prev_x,
                         &b->prev_y,   &b->prev_z,     &b->vel_x,       &b->vel_y,
                         &b->vel_z,    &b->spin_x,     &b->spin_y,      &b->spin_z,
                         &b->radius_m, &b->drag_per_m, &b->roll_factor, &b->restitution,
                         &b->friction, &b->still_s,    &b->mass_kg,     &b->height_m };
    int32_t **ints[] = { &b->owner, &b->awake, &b->free_slots };
    uint8_t **bytes[] = { &b->flags, &b->kind };
    size_t n = (size_t)b->capacity;
    b->storage = calloc(n, ARRAY_LEN(floats) * sizeof(float) + ARRAY_LEN(ints) * sizeof(int32_t) +
                               ARRAY_LEN(bytes));
    if (!b->storage) {
        return false;
    }
    float *first_float = b->storage;
    for (size_t i = 0; i < ARRAY_LEN(floats); i++) {
        *floats[i] = first_float + i * n;
    }
    int32_t *first_int = (int32_t *)(first_float + ARRAY_LEN(floats) * n);
    for (size_t i = 0; i < ARRAY_LEN(ints); i++) {
        *ints[i] = first_int + i * n;
    }
    uint8_t *first_byte = (uint8_t *)(first_int + ARRAY_LEN(ints) * n);
    for (size_t i = 0; i < ARRAY_LEN(bytes); i++) {
        *bytes[i] = first_byte + i * n;
    }
    return true;
}

static bool spawn_is_physical(const BodySpawn *spawn) {
    const float numbers[] = { spawn->pos.x,        spawn->pos.y,        spawn->pos.z,
                              spawn->vel_mps.x,    spawn->vel_mps.y,    spawn->vel_mps.z,
                              spawn->spin_rad_s.x, spawn->spin_rad_s.y, spawn->spin_rad_s.z,
                              spawn->radius_m,     spawn->height_m,     spawn->mass_kg,
                              spawn->restitution,  spawn->friction,     spawn->drag_area_m2 };
    for (size_t i = 0; i < ARRAY_LEN(numbers); i++) {
        if (!isfinite(numbers[i])) {
            return false;
        }
    }
    bool is_sphere = spawn->height_m == 0;
    bool is_capsule = spawn->height_m >= 2 * spawn->radius_m;
    return spawn->radius_m > 0 && spawn->mass_kg > 0 && (is_sphere || is_capsule) &&
           spawn->restitution >= 0 && spawn->friction >= 0 && spawn->drag_area_m2 >= 0;
}

static void write_spawn(Bodies *b, BodyId id, const BodySpawn *spawn) {
    bool can_roll = spawn->height_m == 0;
    Vec3 spin = can_roll ? spawn->spin_rad_s : (Vec3){ 0, 0, 0 };
    b->pos_x[id] = b->prev_x[id] = spawn->pos.x;
    b->pos_y[id] = b->prev_y[id] = spawn->pos.y;
    b->pos_z[id] = b->prev_z[id] = spawn->pos.z;
    b->vel_x[id] = spawn->vel_mps.x;
    b->vel_y[id] = spawn->vel_mps.y;
    b->vel_z[id] = spawn->vel_mps.z;
    b->spin_x[id] = spin.x;
    b->spin_y[id] = spin.y;
    b->spin_z[id] = spin.z;
    b->radius_m[id] = spawn->radius_m;
    b->drag_per_m[id] = 0.5f * b->air_density_kgm3 * spawn->drag_area_m2 / spawn->mass_kg;
    b->roll_factor[id] = can_roll ? SOLID_SPHERE_ROLL_FACTOR : 0;
    b->restitution[id] = spawn->restitution;
    b->friction[id] = spawn->friction;
    b->still_s[id] = 0;
    b->mass_kg[id] = spawn->mass_kg;
    b->height_m[id] = spawn->height_m;
    b->owner[id] = spawn->owner;
    b->kind[id] = (uint8_t)spawn->kind;
    b->flags[id] = (uint8_t)(BODY_ALIVE | (spawn->kinematic ? BODY_KINEMATIC : 0));
}

static void wake(Bodies *b, BodyId id) {
    b->still_s[id] = 0;
    if (b->flags[id] & BODY_ASLEEP) {
        b->flags[id] &= (uint8_t)~BODY_ASLEEP;
        b->awake[b->awake_count++] = id;
    }
}
