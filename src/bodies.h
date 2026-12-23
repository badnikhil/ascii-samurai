/* bodies: the pool of rigid bodies. Spheres and upright capsules fly under
 * gravity and air drag and meet the terrain with impulses: restitution,
 * Coulomb friction, rolling and rolling resistance, then rest and sleep.
 * Everything is SI. A body's position is the centre of its sphere, or of a
 * capsule's lower cap, so its lowest point is radius_m below it.
 *
 * Flight is integrated exactly (a parabola under constant gravity, any step
 * length); drag is applied as its exact solution over each half step, so it is
 * stable for any drag and any step. Contact has no springs and so no stiffness
 * limit. A body moves at most its radius between ground tests: up to
 * BODIES_MAX_SUBSTEPS sub-steps per step, and past that its path is sampled
 * every radius, so speed alone never carries it through the ground.
 *
 * State is one flat array per field; other modules may read the arrays and
 * change a body only through the functions below. */
#ifndef BODIES_H
#define BODIES_H
#include <stdbool.h>
#include <stdint.h>

#include "grid.h"
#include "surface.h"
#include "vec.h"
#include "world.h"

#define BODIES_DEFAULT_CAPACITY 1024
#define BODIES_IMPACT_CAPACITY 256
#define BODIES_MAX_SUBSTEPS 8
#define BODIES_AIR_DENSITY_KGM3 1.225f /* sea level, 15 C */
#define BODIES_REST_SPEED_MPS 0.33f    /* a rebound slower than this is not a bounce */
#define BODIES_SLEEP_SPEED_MPS 0.05f
#define BODIES_SLEEP_AFTER_S 0.5f
#define SPHERE_DRAG_COEFFICIENT 0.47f
#define BODY_NONE (-1)

typedef int32_t BodyId; /* a slot of the pool; stable until the body is removed */

typedef enum {
    BODY_ALIVE = 1 << 0,
    BODY_ASLEEP = 1 << 1,    /* at rest and skipped by the step until something wakes it */
    BODY_KINEMATIC = 1 << 2, /* moved by its owner's velocity: no gravity, drag or contact */
    BODY_GROUNDED = 1 << 3   /* ended the step resting, sliding or rolling on the ground */
} BodyFlag;

typedef enum { BODY_KIND_STONE, BODY_KIND_BLOCK } BodyKind;

typedef struct {
    Vec3 pos;
    Vec3 vel_mps;
    Vec3 spin_rad_s;
    float radius_m;
    float height_m; /* 0 = sphere; otherwise an upright capsule this tall, which cannot roll */
    float mass_kg;
    float restitution, friction; /* the body's own, 0..1; a contact uses the lesser of body and
                                    ground, so 1 means "whatever the ground is" */
    float drag_area_m2;          /* drag coefficient * frontal area */
    BodyKind kind;
    int32_t owner; /* whatever the creator wants to find it by; not read here */
    bool kinematic;
} BodySpawn;

typedef struct { /* a landing hard enough to matter, one per impact */
    BodyId body;
    Vec3 pos; /* the point of the ground that was hit */
    float normal_speed_mps;
    float energy_j; /* kinetic energy the impact removed */
    uint8_t material;
} GroundImpact;

typedef struct {
    int32_t capacity;
    float air_density_kgm3; /* 0 = vacuum: no drag */
} BodiesConfig;

typedef struct {
    /* read and written by the step, in this order */
    float *pos_x, *pos_y, *pos_z;
    float *prev_x, *prev_y, *prev_z; /* pos at the previous step, for render interpolation */
    float *vel_x, *vel_y, *vel_z;
    float *spin_x, *spin_y, *spin_z; /* angular velocity, rad/s */
    float *radius_m;
    float *drag_per_m;  /* 0.5 * air density * drag area / mass: deceleration = this * speed^2 */
    float *roll_factor; /* m r^2 / I: 2.5 for a solid sphere, 0 for a capsule */
    float *restitution, *friction;
    float *still_s; /* how long the body has been at rest, towards sleep */
    /* read by impacts, views and other modules */
    float *mass_kg, *height_m;
    int32_t *owner;
    int32_t *awake;      /* slots the step visits, awake_count of them, in wake order */
    int32_t *free_slots; /* released slots, free_count of them, reused last-in first-out */
    uint8_t *flags;      /* BodyFlag bits */
    uint8_t *kind;       /* BodyKind */
    void *storage;       /* the one allocation behind every array above */
    int32_t capacity;
    int32_t slot_end; /* one past the highest slot ever used: the range to scan for BODY_ALIVE */
    int32_t count, awake_count, free_count;
    int32_t dropped_adds; /* adds refused because the pool was full */
    float air_density_kgm3;
    GroundImpact impacts[BODIES_IMPACT_CAPACITY]; /* this step's, cleared by the next step */
    int32_t impact_count, dropped_impacts;
} Bodies;

MUST_CHECK bool bodies_init(Bodies *b, const BodiesConfig *config); /* all memory is taken here */
void bodies_shutdown(Bodies *b);

/* a stone-like solid sphere at rest that takes its bounce and grip from the ground */
BodySpawn body_spawn_sphere(Vec3 pos, float radius_m, float mass_kg);

/* BODY_NONE when the pool is full (counted in dropped_adds) or the spawn is not physical:
 * non-finite numbers, radius or mass not above zero, a capsule shorter than its diameter */
BodyId bodies_add(Bodies *b, const BodySpawn *spawn);
void bodies_remove(Bodies *b, BodyId id);

/* one fixed step: clears the impact list, moves every awake body, refills the list */
void bodies_step(Bodies *b, const Terrain *terrain, const SurfaceQuery *surface, float dt_s);

void bodies_apply_impulse(Bodies *b, BodyId id, Vec3 impulse_ns); /* at the centre; wakes it */
void bodies_set_velocity(Bodies *b, BodyId id, Vec3 vel_mps);     /* wakes it */

Vec3 bodies_pos_at(const Bodies *b, BodyId id, float alpha); /* alpha 0 = previous step, 1 = now */
uint32_t bodies_hash(const Bodies *b); /* every live body's state, bit for bit */

static inline bool bodies_is_grounded(const Bodies *b, BodyId id) {
    return (b->flags[id] & BODY_GROUNDED) != 0;
}
#endif
