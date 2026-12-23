#include "bodies.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define SOLID_SPHERE_ROLL_FACTOR 2.5f    /* m r^2 / I with I = 2/5 m r^2 */
#define DRILL_PATCH_FACTOR (2.0f / 3.0f) /* torque of a friction disc of radius a: 2/3 mu N a */
#define MAX_SWEEP_SAMPLES 64             /* ground tests per sub-step for a very fast body */
#define NO_CONTACT (-1.0f)
#define FNV_OFFSET 2166136261u
#define FNV_PRIME 16777619u

typedef struct { /* one body's working copy for the length of its step */
    BodyId id;
    Vec3 pos, vel, spin;
    float radius_m, drag_per_m, roll_factor, restitution, friction;
    bool grounded;
} BodyState;

typedef struct {
    Bodies *bodies;
    const Terrain *terrain;
    const SurfaceQuery *surface;
} StepContext;

typedef struct { /* the ground where a body touches it, with the pair's coefficients */
    TerrainSample ground;
    Vec3 normal;
    float restitution, friction, rolling_resistance;
    uint8_t material;
} Contact;

typedef struct { /* motion in the contact plane, m/s */
    Vec3 slide;  /* the centre's velocity */
    Vec3 roll;   /* the velocity the centre would have if it rolled with the present spin */
} Tangent;

static bool allocate_arrays(Bodies *b);
static bool spawn_is_physical(const BodySpawn *spawn);
static void write_spawn(Bodies *b, BodyId id, const BodySpawn *spawn);
static void wake(Bodies *b, BodyId id);
static uint32_t hash_bytes(uint32_t hash, const void *bytes, size_t count);
static bool body_step(const StepContext *ctx, BodyId id, float dt_s);
static void move_kinematic(Bodies *b, BodyId id, float dt_s);
static void fall_asleep(Bodies *b, BodyId id);
static BodyState body_load(const Bodies *b, BodyId id);
static void body_store(Bodies *b, const BodyState *s);
static float rest_speed_mps(const BodyState *s);
static void substep(const StepContext *ctx, BodyState *s, float step_s, int32_t samples);
static void apply_drag(BodyState *s, float duration_s);
static float first_contact_s(const BodyState *s, const Terrain *terrain, float duration_s,
                             int32_t samples);
static Vec3 flight_pos(const BodyState *s, float after_s);
static void fly(BodyState *s, float duration_s);
static void touch_ground(const StepContext *ctx, BodyState *s, float remaining_s);
static Contact contact_under(const StepContext *ctx, const BodyState *s);
static void hit_ground(const StepContext *ctx, BodyState *s, const Contact *c, float restitution);
static void record_impact(Bodies *b, const GroundImpact *impact);
static void stay_on_ground(const StepContext *ctx, BodyState *s, const Contact *c,
                           float duration_s);
static void contact_impulse(BodyState *s, const Contact *c, float restitution);
static Tangent friction_response(Tangent before, float roll_factor, float grip_mps,
                                 float roll_drag_mps);
static void pay_for_climb(BodyState *s, float climb_m);
static float kinetic_energy_j_per_kg(const BodyState *s);
static float clearance_m(const Terrain *terrain, Vec3 pos, float radius_m);
static float steepness(const TerrainSample *ground);

/* ponytail: the handful of vector operations the step needs; use the shared
 * math kit's vec3_* once vec.h has them */
static inline Vec3 v3_add(Vec3 a, Vec3 b) {
    return (Vec3){ a.x + b.x, a.y + b.y, a.z + b.z };
}
static inline Vec3 v3_sub(Vec3 a, Vec3 b) {
    return (Vec3){ a.x - b.x, a.y - b.y, a.z - b.z };
}
static inline Vec3 v3_scale(Vec3 a, float k) {
    return (Vec3){ a.x * k, a.y * k, a.z * k };
}
static inline float v3_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline Vec3 v3_cross(Vec3 a, Vec3 b) {
    return (Vec3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
static inline float v3_len(Vec3 a) {
    return sqrtf(v3_dot(a, a));
}
static inline Vec3 v3_shortened(Vec3 a, float by) { /* never reversed: zero when by >= length */
    float len = v3_len(a);
    return len > by ? v3_scale(a, 1 - by / len) : (Vec3){ 0, 0, 0 };
}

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

void bodies_step(Bodies *b, const Terrain *terrain, const SurfaceQuery *surface, float dt_s) {
    assert(b && terrain && surface);
    StepContext ctx = { b, terrain, surface };
    b->impact_count = 0;
    int32_t still_awake = 0;
    for (int32_t k = 0; k < b->awake_count; k++) {
        BodyId id = b->awake[k];
        if (body_step(&ctx, id, dt_s)) {
            b->awake[still_awake++] = id;
        }
    }
    b->awake_count = still_awake;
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
    uint32_t hash = FNV_OFFSET;
    for (BodyId id = 0; id < b->slot_end; id++) {
        if (!(b->flags[id] & BODY_ALIVE)) {
            continue;
        }
        float state[] = {
            b->pos_x[id], b->pos_y[id],  b->pos_z[id],  b->vel_x[id],  b->vel_y[id],
            b->vel_z[id], b->spin_x[id], b->spin_y[id], b->spin_z[id], b->still_s[id]
        };
        hash = hash_bytes(hash, &id, sizeof id);
        hash = hash_bytes(hash, state, sizeof state);
        hash = hash_bytes(hash, &b->flags[id], sizeof b->flags[id]);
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

static uint32_t hash_bytes(uint32_t hash, const void *bytes, size_t count) {
    const uint8_t *byte = bytes;
    for (size_t i = 0; i < count; i++) {
        hash = (hash ^ byte[i]) * FNV_PRIME;
    }
    return hash;
}

/* false when the body went to sleep and leaves the awake list */
static bool body_step(const StepContext *ctx, BodyId id, float dt_s) {
    Bodies *b = ctx->bodies;
    b->prev_x[id] = b->pos_x[id];
    b->prev_y[id] = b->pos_y[id];
    b->prev_z[id] = b->pos_z[id];
    if (b->flags[id] & BODY_KINEMATIC) {
        move_kinematic(b, id, dt_s);
        return true;
    }
    if (b->still_s[id] >= BODIES_SLEEP_AFTER_S) {
        fall_asleep(b, id);
        return false;
    }
    BodyState s = body_load(b, id);
    float speed_before_mps = rest_speed_mps(&s);
    /* at most one radius of travel between ground tests: sub-steps first, then samples */
    float radii = (v3_len(s.vel) + GRAVITY_MPS2 * dt_s) * dt_s / s.radius_m;
    int32_t substeps = (int32_t)clampf(ceilf(radii), 1, BODIES_MAX_SUBSTEPS);
    int32_t samples = (int32_t)clampf(ceilf(radii / (float)substeps), 1, MAX_SWEEP_SAMPLES);
    for (int32_t i = 0; i < substeps; i++) {
        substep(ctx, &s, dt_s / (float)substeps, samples);
    }
    body_store(b, &s);
    float speed_mps = rest_speed_mps(&s);
    /* a body that is speeding up is leaving rest, however slow it still is */
    bool settling =
        s.grounded && speed_mps < BODIES_SLEEP_SPEED_MPS && speed_mps <= speed_before_mps;
    b->still_s[id] = settling ? b->still_s[id] + dt_s : 0;
    return true;
}

static void move_kinematic(Bodies *b, BodyId id, float dt_s) {
    b->pos_x[id] += b->vel_x[id] * dt_s;
    b->pos_y[id] += b->vel_y[id] * dt_s;
    b->pos_z[id] += b->vel_z[id] * dt_s;
}

static void fall_asleep(Bodies *b, BodyId id) {
    b->vel_x[id] = b->vel_y[id] = b->vel_z[id] = 0;
    b->spin_x[id] = b->spin_y[id] = b->spin_z[id] = 0;
    b->flags[id] |= BODY_ASLEEP;
}

static BodyState body_load(const Bodies *b, BodyId id) {
    return (BodyState){ .id = id,
                        .pos = { b->pos_x[id], b->pos_y[id], b->pos_z[id] },
                        .vel = { b->vel_x[id], b->vel_y[id], b->vel_z[id] },
                        .spin = { b->spin_x[id], b->spin_y[id], b->spin_z[id] },
                        .radius_m = b->radius_m[id],
                        .drag_per_m = b->drag_per_m[id],
                        .roll_factor = b->roll_factor[id],
                        .restitution = b->restitution[id],
                        .friction = b->friction[id],
                        .grounded = (b->flags[id] & BODY_GROUNDED) != 0 };
}

static void body_store(Bodies *b, const BodyState *s) {
    BodyId id = s->id;
    b->pos_x[id] = s->pos.x;
    b->pos_y[id] = s->pos.y;
    b->pos_z[id] = s->pos.z;
    b->vel_x[id] = s->vel.x;
    b->vel_y[id] = s->vel.y;
    b->vel_z[id] = s->vel.z;
    b->spin_x[id] = s->spin.x;
    b->spin_y[id] = s->spin.y;
    b->spin_z[id] = s->spin.z;
    uint8_t others = b->flags[id] & (uint8_t)~BODY_GROUNDED;
    b->flags[id] = (uint8_t)(others | (s->grounded ? BODY_GROUNDED : 0));
}

/* the faster of the centre and the rim: zero only when nothing moves */
static float rest_speed_mps(const BodyState *s) {
    return fmaxf(v3_len(s->vel), v3_len(s->spin) * s->radius_m);
}

/* drag is split around the motion (half before, half after), which keeps the
 * step second-order and leaves the drag-free flight exact */
static void substep(const StepContext *ctx, BodyState *s, float step_s, int32_t samples) {
    apply_drag(s, 0.5f * step_s);
    float contact_s = first_contact_s(s, ctx->terrain, step_s, samples);
    if (contact_s == NO_CONTACT) {
        fly(s, step_s);
    } else {
        fly(s, contact_s);
        touch_ground(ctx, s, step_s - contact_s);
    }
    apply_drag(s, 0.5f * step_s);
}

/* the exact solution of dv/dt = -k |v| v over the interval: it can only slow
 * the body, whatever k and the interval are */
static void apply_drag(BodyState *s, float duration_s) {
    if (s->drag_per_m > 0) {
        float speed_mps = v3_len(s->vel);
        s->vel = v3_scale(s->vel, 1 / (1 + s->drag_per_m * speed_mps * duration_s));
    }
}

/* when the flight path first touches the ground within the interval, or
 * NO_CONTACT. The path is tested at `samples` evenly spaced times and the
 * crossing is placed by linear interpolation between the two tests around it. */
static float first_contact_s(const BodyState *s, const Terrain *terrain, float duration_s,
                             int32_t samples) {
    float before_s = 0, clear_before_m = 0;
    for (int32_t k = 1; k <= samples; k++) {
        float at_s = duration_s * (float)k / (float)samples;
        float clear_m = clearance_m(terrain, flight_pos(s, at_s), s->radius_m);
        if (clear_m <= 0) {
            if (k == 1 && !s->grounded) { /* a grounded body starts exactly on the surface */
                clear_before_m = clearance_m(terrain, s->pos, s->radius_m);
            }
            float crossing = clear_before_m > 0 ? clear_before_m / (clear_before_m - clear_m) : 0;
            return before_s + (at_s - before_s) * crossing;
        }
        before_s = at_s;
        clear_before_m = clear_m;
    }
    return NO_CONTACT;
}

static Vec3 flight_pos(const BodyState *s, float after_s) {
    Vec3 pos = v3_add(s->pos, v3_scale(s->vel, after_s));
    pos.z -= 0.5f * GRAVITY_MPS2 * after_s * after_s;
    return pos;
}

static void fly(BodyState *s, float duration_s) {
    if (duration_s > 0) {
        s->pos = flight_pos(s, duration_s);
        s->vel.z -= GRAVITY_MPS2 * duration_s;
        s->grounded = false;
    }
}

/* the body has reached the ground with `remaining_s` of its sub-step left: it
 * bounces and flies on, or stays in contact for the rest */
static void touch_ground(const StepContext *ctx, BodyState *s, float remaining_s) {
    Contact c = contact_under(ctx, s);
    float approach_mps = -v3_dot(s->vel, c.normal);
    bool bounces = c.restitution * approach_mps > BODIES_REST_SPEED_MPS;
    if (approach_mps > 0) {
        hit_ground(ctx, s, &c, bounces ? c.restitution : 0);
    }
    if (bounces) {
        fly(s, remaining_s);
        s->grounded = false;
    } else {
        stay_on_ground(ctx, s, &c, remaining_s);
    }
}

static Contact contact_under(const StepContext *ctx, const BodyState *s) {
    TerrainSample ground = terrain_sample(ctx->terrain, s->pos.x, s->pos.y);
    float up = 1 / steepness(&ground);
    uint8_t material = surface_material_at(ctx->surface, s->pos.x, s->pos.y);
    const SurfaceProps *props = &ctx->surface->materials[material];
    return (Contact){ .ground = ground,
                      .normal = { -ground.slope_x * up, -ground.slope_y * up, up },
                      .restitution = fminf(s->restitution, props->restitution),
                      .friction = fminf(s->friction, props->friction),
                      .rolling_resistance = props->rolling_resistance,
                      .material = material };
}

static void hit_ground(const StepContext *ctx, BodyState *s, const Contact *c, float restitution) {
    float approach_mps = -v3_dot(s->vel, c->normal);
    float energy_before = kinetic_energy_j_per_kg(s);
    contact_impulse(s, c, restitution);
    if (approach_mps > BODIES_REST_SPEED_MPS) {
        float lost_j_per_kg = energy_before - kinetic_energy_j_per_kg(s);
        GroundImpact impact = { .body = s->id,
                                .pos = v3_sub(s->pos, v3_scale(c->normal, s->radius_m)),
                                .normal_speed_mps = approach_mps,
                                .energy_j = lost_j_per_kg * ctx->bodies->mass_kg[s->id],
                                .material = c->material };
        record_impact(ctx->bodies, &impact);
    }
}

static void record_impact(Bodies *b, const GroundImpact *impact) {
    if (b->impact_count == BODIES_IMPACT_CAPACITY) {
        b->dropped_impacts++;
        return;
    }
    b->impacts[b->impact_count++] = *impact;
}

/* resting, sliding or rolling for `duration_s`: gravity acts, the ground
 * answers with whatever normal and friction impulse the contact needs, and the
 * body moves with the mean of its velocity before and after, which is exact
 * for the constant acceleration of a plane. Then it is put on the surface:
 * where the ground bends away from that plane, the height the body gains or
 * loses by following it is paid from, or returned to, its kinetic energy. */
static void stay_on_ground(const StepContext *ctx, BodyState *s, const Contact *c,
                           float duration_s) {
    Vec3 from = s->pos, vel_before = s->vel;
    float lift_from_m = s->radius_m * steepness(&c->ground);
    s->vel.z -= GRAVITY_MPS2 * duration_s;
    contact_impulse(s, c, 0);
    s->pos = v3_add(from, v3_scale(v3_add(vel_before, s->vel), 0.5f * duration_s));
    TerrainSample ground = terrain_sample(ctx->terrain, s->pos.x, s->pos.y);
    float lift_m = s->radius_m * steepness(&ground);
    double along_plane_m = (double)c->ground.slope_x * (double)(s->pos.x - from.x) +
                           (double)c->ground.slope_y * (double)(s->pos.y - from.y);
    double bend_m = ground.height_m - c->ground.height_m - along_plane_m;
    pay_for_climb(s, (float)bend_m + (lift_m - lift_from_m));
    s->pos.z = (float)(ground.height_m + (double)lift_m);
    s->grounded = true;
}

/* the ground's impulse on a body moving into it: the normal part reverses the
 * approach by `restitution`, the tangential part is friction at the contact
 * point, limited by Coulomb's law, and it is what makes a sphere spin */
static void contact_impulse(BodyState *s, const Contact *c, float restitution) {
    float normal_speed_mps = v3_dot(s->vel, c->normal);
    if (normal_speed_mps >= 0) {
        return;
    }
    float normal_kick_mps = -(1 + restitution) * normal_speed_mps; /* impulse per kg */
    float spin_about_normal = v3_dot(s->spin, c->normal);
    Tangent before = { v3_sub(s->vel, v3_scale(c->normal, normal_speed_mps)),
                       v3_scale(v3_cross(s->spin, c->normal), s->radius_m) };
    Tangent after = friction_response(before, s->roll_factor, c->friction * normal_kick_mps,
                                      c->rolling_resistance * normal_kick_mps);
    /* spin about the normal is slowed by friction over the contact patch, whose
     * radius is rolling_resistance * radius_m */
    float drill_rad_s = DRILL_PATCH_FACTOR * c->friction * c->rolling_resistance * s->roll_factor *
                        normal_kick_mps / s->radius_m;
    float spin_kept = fabsf(spin_about_normal) > drill_rad_s
                          ? spin_about_normal - copysignf(drill_rad_s, spin_about_normal)
                          : 0;
    s->vel = v3_add(after.slide, v3_scale(c->normal, -restitution * normal_speed_mps));
    s->spin = v3_add(v3_scale(c->normal, spin_kept),
                     v3_scale(v3_cross(c->normal, after.roll), 1 / s->radius_m));
}

/* friction and rolling resistance for one normal impulse. `grip_mps` is the
 * largest friction impulse per kg (mu * normal impulse), `roll_drag_mps` the
 * rolling-resistance coefficient times the normal impulse per kg.
 * Friction acts at the contact point, so it cannot change the angular
 * momentum about that point: if it can stop the slip, slide and roll meet at
 * (roll_factor * slide + roll) / (roll_factor + 1), less what rolling
 * resistance takes; a body within both limits stops dead and stays. Otherwise
 * it keeps slipping, with the full friction impulse towards that state (which
 * is against the slip when there is no rolling resistance). */
static Tangent friction_response(Tangent before, float roll_factor, float grip_mps,
                                 float roll_drag_mps) {
    float share = 1 / (1 + roll_factor);
    Vec3 rolling = v3_scale(v3_add(v3_scale(before.slide, roll_factor), before.roll), share);
    rolling = v3_shortened(rolling, roll_factor * roll_drag_mps * share);
    Vec3 change = v3_sub(rolling, before.slide);
    float change_mps = v3_len(change);
    if (change_mps <= grip_mps) {
        return (Tangent){ rolling, rolling };
    }
    Vec3 kick = v3_scale(change, grip_mps / change_mps);
    Vec3 roll = v3_sub(before.roll, v3_scale(kick, roll_factor));
    return (Tangent){ v3_add(before.slide, kick), v3_shortened(roll, roll_factor * roll_drag_mps) };
}

static void pay_for_climb(BodyState *s, float climb_m) {
    float energy = kinetic_energy_j_per_kg(s);
    if (energy > 0) {
        float kept = sqrtf(fmaxf(0, 1 - GRAVITY_MPS2 * climb_m / energy));
        s->vel = v3_scale(s->vel, kept);
        s->spin = v3_scale(s->spin, kept);
    }
}

/* translation plus rotation, with I = m r^2 / roll_factor */
static float kinetic_energy_j_per_kg(const BodyState *s) {
    float linear = 0.5f * v3_dot(s->vel, s->vel);
    float rim_speed_sq = v3_dot(s->spin, s->spin) * s->radius_m * s->radius_m;
    return s->roll_factor > 0 ? linear + 0.5f * rim_speed_sq / s->roll_factor : linear;
}

/* distance from the body's surface to the tangent plane of the ground under
 * its centre; negative when it has sunk in.
 * ponytail: one plane, taken under the centre. At a sharp convex edge (a cliff
 * top) the far side's plane is used a body radius early; sample a second plane
 * at the contact footprint when the terrain gets edges like that. */
static float clearance_m(const Terrain *terrain, Vec3 pos, float radius_m) {
    TerrainSample ground = terrain_sample(terrain, pos.x, pos.y);
    return (float)((double)pos.z - ground.height_m) / steepness(&ground) - radius_m;
}

/* 1 / (the z of the unit normal): how much longer the slope is than its plan */
static float steepness(const TerrainSample *ground) {
    return sqrtf(1 + ground->slope_x * ground->slope_x + ground->slope_y * ground->slope_y);
}
