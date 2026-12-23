#include "bodies.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "bodies_internal.h"
#include "fnv.h"

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define SOLID_SPHERE_ROLL_FACTOR 2.5f /* m r^2 / I with I = 2/5 m r^2 */

static bool allocate_arrays(Bodies *b);
static uint32_t body_hash(uint32_t hash, const Bodies *b, BodyId id);
static bool is_at_most(Vec3 v, float limit);
static bool spawn_is_physical(const BodySpawn *s);
static float drag_per_m(const Bodies *b, const BodySpawn *spawn);
static void write_spawn(Bodies *b, BodyId id, const BodySpawn *spawn);

bool bodies_init(Bodies *b, const BodiesConfig *config) {
    assert(b && config);
    *b = (Bodies){ .capacity = config->capacity,
                   .air_density_kgm3 = config->air_density_kgm3,
                   .meet = config->meet };
    if (config->capacity <= 0 || !allocate_arrays(b) || !meetings_init(b)) {
        fprintf(stderr, "bodies: cannot allocate a pool of %d bodies\n", config->capacity);
        bodies_shutdown(b);
        return false;
    }
    return true;
}

void bodies_shutdown(Bodies *b) {
    assert(b);
    meetings_shutdown(b);
    free(b->storage);
    *b = (Bodies){ 0 };
}

BodySpawn body_spawn_sphere(Vec3 pos, float radius_m, float mass_kg) {
    return (BodySpawn){ .pos = pos,
                        .radius_m = radius_m,
                        .mass_kg = mass_kg,
                        .restitution = 1.0f,
                        .friction = 1.0f,
                        .drag_area_m2 = SPHERE_DRAG_COEFFICIENT * PI_F * radius_m * radius_m };
}

BodyId bodies_add(Bodies *b, const BodySpawn *spawn) {
    assert(b && spawn);
    if (!spawn_is_physical(spawn) || !isfinite(drag_per_m(b, spawn))) {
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
    if (b->meet) {
        cell_grid_remove(&b->near, id);
        meetings_forget(b, id);
        bodies_wake_near(b, (Vec2){ b->pos_x[id], b->pos_y[id] }, b->radius_m[id] + BODIES_TOUCH_M);
    }
    b->free_slots[b->free_count++] = id;
    b->count--;
}

bool bodies_apply_impulse(Bodies *b, BodyId id, Vec3 impulse_ns) {
    assert(b && (b->flags[id] & BODY_ALIVE));
    if (b->flags[id] & BODY_KINEMATIC) {
        return true;
    }
    Vec3 vel = { b->vel_x[id], b->vel_y[id], b->vel_z[id] };
    return bodies_set_velocity(b, id, vec3_add(vel, vec3_scale(impulse_ns, 1 / b->mass_kg[id])));
}

bool bodies_set_velocity(Bodies *b, BodyId id, Vec3 vel_mps) {
    assert(b && (b->flags[id] & BODY_ALIVE));
    if (!is_at_most(vel_mps, BODIES_MAX_SPEED_MPS)) {
        return false;
    }
    b->vel_x[id] = vel_mps.x;
    b->vel_y[id] = vel_mps.y;
    b->vel_z[id] = vel_mps.z;
    body_wake(b, id);
    return true;
}

void bodies_carry(Bodies *b, BodyId id, Vec3 from, Vec3 to, float dt_s) {
    assert(b && dt_s > 0 && (b->flags[id] & BODY_KINEMATIC));
    b->pos_x[id] = from.x;
    b->pos_y[id] = from.y;
    b->pos_z[id] = from.z;
    b->vel_x[id] = (to.x - from.x) / dt_s;
    b->vel_y[id] = (to.y - from.y) / dt_s;
    b->vel_z[id] = (to.z - from.z) / dt_s;
}

void bodies_put_back(Bodies *b, BodyId id, float share) {
    assert(b && (b->flags[id] & BODY_ALIVE) && share >= 0 && share <= 1);
    const Vec3 at = bodies_pos_at(b, id, share);
    b->pos_x[id] = at.x;
    b->pos_y[id] = at.y;
    b->pos_z[id] = at.z;
    body_wake(b, id);
}

/* ponytail: looks at every body; ask the grid when things fall over by the hundred */
void bodies_wake_near(Bodies *b, Vec2 at, float radius_m) {
    for (BodyId id = 0; id < b->slot_end; id++) {
        Vec2 away = { b->pos_x[id] - at.x, b->pos_y[id] - at.y };
        if ((b->flags[id] & BODY_ASLEEP) && vec2_len(away) <= radius_m + b->radius_m[id]) {
            body_wake(b, id);
        }
    }
}

Vec3 bodies_pos_at(const Bodies *b, BodyId id, float alpha) {
    Vec3 prev = { b->prev_x[id], b->prev_y[id], b->prev_z[id] };
    Vec3 pos = { b->pos_x[id], b->pos_y[id], b->pos_z[id] };
    return vec3_lerp(prev, pos, alpha);
}

int32_t bodies_proxies(const Bodies *b, BodyProxy *out, int32_t max, BodyId without) {
    int32_t written = 0;
    for (BodyId id = 0; id < b->slot_end && written < max; id++) {
        if (id != without && b->flags[id] & BODY_ALIVE) {
            float r = b->radius_m[id];
            out[written++] = (BodyProxy){ { b->pos_x[id], b->pos_y[id], b->pos_z[id] - r },
                                          { b->vel_x[id], b->vel_y[id], b->vel_z[id] },
                                          r,
                                          2 * r + b->shaft_m[id],
                                          b->mass_kg[id] };
        }
    }
    return written;
}

/* the order of the awake and free lists too: it decides the order of the impacts and which slot
 * the next body gets; and what each contact carried. Not prev_*: a step writes it before anything
 * reads it. */
uint32_t bodies_hash(const Bodies *b) {
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, &b->capacity, sizeof b->capacity);
    hash = fnv1a_bytes(hash, &b->slot_end, sizeof b->slot_end);
    hash = fnv1a_bytes(hash, &b->air_density_kgm3, sizeof b->air_density_kgm3);
    hash = fnv1a_bytes(hash, &b->seen_changes, sizeof b->seen_changes);
    hash = fnv1a_bytes(hash, b->awake, (size_t)b->awake_count * sizeof *b->awake);
    hash = fnv1a_bytes(hash, b->free_slots, (size_t)b->free_count * sizeof *b->free_slots);
    for (BodyId id = 0; id < b->slot_end; id++) {
        if (b->flags[id] & BODY_ALIVE) {
            hash = body_hash(hash, b, id);
        }
    }
    return meetings_hash(hash, b);
}

/* one block, carved into the arrays: floats, then ints, then bytes, so each
 * kind is aligned */
static bool allocate_arrays(Bodies *b) {
    float **floats[] = { &b->pos_x,    &b->pos_y,      &b->pos_z,       &b->prev_x,
                         &b->prev_y,   &b->prev_z,     &b->vel_x,       &b->vel_y,
                         &b->vel_z,    &b->spin_x,     &b->spin_y,      &b->spin_z,
                         &b->radius_m, &b->drag_per_m, &b->roll_factor, &b->restitution,
                         &b->friction, &b->still_s,    &b->mass_kg,     &b->push_x,
                         &b->push_y,   &b->push_z,     &b->spent_s,     &b->shaft_m };
    int32_t **ints[] = { &b->awake, &b->free_slots };
    uint8_t **bytes[] = { &b->flags };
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

static uint32_t body_hash(uint32_t hash, const Bodies *b, BodyId id) {
    const float state[] = {
        b->pos_x[id],    b->pos_y[id],   b->pos_z[id],      b->vel_x[id],       b->vel_y[id],
        b->vel_z[id],    b->spin_x[id],  b->spin_y[id],     b->spin_z[id],      b->still_s[id],
        b->radius_m[id], b->mass_kg[id], b->drag_per_m[id], b->roll_factor[id], b->restitution[id],
        b->friction[id], b->shaft_m[id],
    };
    hash = fnv1a_bytes(hash, &id, sizeof id);
    hash = fnv1a_bytes(hash, state, sizeof state);
    return fnv1a_bytes(hash, &b->flags[id], sizeof b->flags[id]);
}

/* every comparison is false for NaN */
static bool is_at_most(Vec3 v, float limit) {
    return fabsf(v.x) <= limit && fabsf(v.y) <= limit && fabsf(v.z) <= limit &&
           vec3_len(v) <= limit;
}

static bool spawn_is_physical(const BodySpawn *s) {
    bool is_sphere = s->height_m == 0;
    bool is_capsule = s->height_m >= 2 * s->radius_m && s->height_m <= BODIES_MAX_COORDINATE_M;
    bool has_size = s->radius_m >= BODIES_MIN_RADIUS_M && s->radius_m <= BODIES_MAX_COORDINATE_M &&
                    (is_sphere || is_capsule);
    bool has_mass = s->mass_kg > 0 && s->mass_kg <= BODIES_MAX_MASS_KG && isfinite(1 / s->mass_kg);
    bool has_surface = s->restitution >= 0 && s->restitution <= 1 && s->friction >= 0 &&
                       isfinite(s->friction) && s->drag_area_m2 >= 0;
    bool has_motion = is_at_most(s->pos, BODIES_MAX_COORDINATE_M) &&
                      is_at_most(s->vel_mps, BODIES_MAX_SPEED_MPS) &&
                      is_at_most(s->spin_rad_s, BODIES_MAX_SPEED_MPS / s->radius_m);
    return has_size && has_mass && has_surface && has_motion;
}

static float drag_per_m(const Bodies *b, const BodySpawn *spawn) {
    return 0.5f * b->air_density_kgm3 * spawn->drag_area_m2 / spawn->mass_kg;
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
    b->drag_per_m[id] = drag_per_m(b, spawn);
    b->roll_factor[id] = can_roll ? SOLID_SPHERE_ROLL_FACTOR : 0;
    b->restitution[id] = spawn->restitution;
    b->friction[id] = spawn->friction;
    b->still_s[id] = 0;
    b->mass_kg[id] = spawn->mass_kg;
    b->shaft_m[id] = can_roll ? 0 : spawn->height_m - 2 * spawn->radius_m;
    b->flags[id] = (uint8_t)(BODY_ALIVE | (spawn->kinematic ? BODY_KINEMATIC : 0));
}

void body_wake(Bodies *b, BodyId id) {
    b->still_s[id] = 0;
    if (b->flags[id] & BODY_ASLEEP) {
        b->flags[id] &= (uint8_t)~BODY_ASLEEP;
        b->awake[b->awake_count++] = id;
    }
}
