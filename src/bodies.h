/* bodies: the pool of rigid bodies. Spheres and upright capsules fly under
 * gravity and the drag of still air and meet the terrain, the static colliders
 * and each other with impulses: restitution, Coulomb friction, rolling and
 * rolling resistance, then rest and sleep. Everything is SI. A body's position is the centre of its
 * sphere, or of a capsule's lower cap; it rests with that point radius_m straight above the ground.
 *
 * Flight is integrated exactly (a parabola under constant gravity, any step
 * length); drag is applied as its exact solution over each half step, so it is
 * stable for any drag and any step. Gravity acts once per step, so nothing falls
 * slower than g dt^2 / 2 per step (0.08 m/s at 60 Hz): right for stones and
 * leaves, not for dust. Contact has no springs and so no stiffness limit. An
 * impact is placed at the time the path crosses the ground, and no body ends a
 * step under it. The path is tested every radius of travel, at most 64 times a
 * step: a body that moves more than 64 radii per step (115 m/s for a 3 cm
 * stone) can miss a ridge its path only grazes. Colliders are never missed.
 * Bodies meet each other at the time their paths cross, also after a bounce.
 * Bodies that lie on each other hold up to about 20 times their own mass. Above
 * that the light ones give way: at 40 times they are pushed out from under it or
 * through each other. Make a boulder that lies on pebbles a collider.
 *
 * State is one flat array per field; other modules may read the arrays and
 * change a body only through the functions below. */
#ifndef BODIES_H
#define BODIES_H
#include <stdbool.h>
#include <stdint.h>

#include "cell_grid.h"
#include "colliders.h"
#include "must_check.h"
#include "surface.h"
#include "terrain.h"
#include "vec.h"

#define BODIES_DEFAULT_CAPACITY 1024
#define BODIES_IMPACT_CAPACITY 256
#define BODIES_REST_SPEED_MPS 0.33f /* a rebound slower than this is not a bounce */
#define BODIES_SLEEP_SPEED_MPS 0.05f
#define BODIES_SLEEP_AFTER_S 0.5f
#define SPHERE_DRAG_COEFFICIENT 0.47f
/* closer than this at the start of a step, two things push on each other for the whole step */
#define BODIES_TOUCH_M 1e-3f
/* What the pool takes. Inside these limits no speed, spin or position can overflow. */
#define BODIES_MAX_SPEED_MPS 1e4f /* of the centre, and of the rim from spin */
#define BODIES_MAX_COORDINATE_M 1e6f
#define BODIES_MIN_RADIUS_M 1e-3f
#define BODIES_MAX_MASS_KG 1e9f
#define BODY_NONE (-1)

typedef int32_t BodyId; /* a slot of the pool; stable until the body is removed */

typedef enum {
    BODY_ALIVE = 1 << 0,
    BODY_ASLEEP = 1 << 1,    /* at rest and skipped by the step until something wakes it */
    BODY_KINEMATIC = 1 << 2, /* moved by its owner's velocity: no gravity, no ground, no collider.
                                What it meets pushes it sideways by its mass, within
                                the step; up and down its owner holds it, and it steps
                                over what is low */
    BODY_GROUNDED = 1 << 3,  /* ended the step resting, sliding or rolling on the terrain itself;
                                not set by standing on a collider or on another body */
    /* only within a step: */
    BODY_MET = 1 << 4,           /* push and spent_s hold for this step */
    BODY_NEAR_COLLIDER = 1 << 5, /* its path has to be tested against the colliders */
    BODY_SEARCHED = 1 << 6,      /* its neighbours are listed */
    BODY_PARTNER = 1 << 7,       /* while the neighbours of another are listed: it is one */
    BODY_STEP_FLAGS = BODY_MET | BODY_NEAR_COLLIDER | BODY_SEARCHED
} BodyFlag;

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
    bool kinematic;              /* for one that nothing moves: BODIES_MAX_MASS_KG */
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
    bool meet; /* bodies bounce off and lie on each other; off for a crowd that only meets the
                  ground and the colliders */
} BodiesConfig;

typedef struct { /* what grass, water and snow need to know of a body, whatever it is */
    Vec3 foot;   /* the middle of its lower end */
    Vec3 vel_mps;
    float radius_m, height_m, mass_kg;
} BodyProxy;

typedef struct { /* what does not move, borrowed for a step */
    const Terrain *terrain;
    const SurfaceQuery *surface;
    const Colliders *colliders; /* NULL = none */
} BodySurroundings;

typedef struct BodyMeetings BodyMeetings; /* scratch of a step, see bodies_meet.c */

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
    float *still_s; /* time at rest so far, towards sleep */
    /* only for a body with BODY_MET: what others push it with this step, and how much of the step
     * it has already moved */
    float *push_x, *push_y, *push_z; /* m/s^2 */
    float *spent_s;
    /* read by impacts, views and other modules */
    float *mass_kg;
    float *shaft_m;      /* from the centre of the lower cap to that of the upper; 0 = sphere */
    int32_t *awake;      /* slots the step visits, awake_count of them, in wake order */
    int32_t *free_slots; /* released slots, free_count of them, reused last-in first-out */
    uint8_t *flags;      /* BodyFlag bits */
    void *storage;       /* the one allocation behind every array above */
    CellGrid near;       /* where every body is, when they meet each other */
    BodyMeetings *meetings;
    int32_t capacity;
    int32_t slot_end; /* one past the highest slot ever used: the range to scan for BODY_ALIVE */
    int32_t count, awake_count, free_count;
    int32_t dropped_adds; /* adds refused because the pool was full */
    float air_density_kgm3;
    GroundImpact impacts[BODIES_IMPACT_CAPACITY]; /* this step's, cleared by the next step */
    int32_t impact_count, dropped_impacts;
    uint32_t seen_changes;    /* of the colliders, when they were last stepped among them */
    int32_t dropped_meetings; /* neighbours left out because a list was full */
    bool meet;
} Bodies;

MUST_CHECK bool bodies_init(Bodies *b, const BodiesConfig *config); /* all memory is taken here */
void bodies_shutdown(Bodies *b);

/* a stone-like solid sphere at rest that takes its bounce and grip from the ground */
BodySpawn body_spawn_sphere(Vec3 pos, float radius_m, float mass_kg);

/* BODY_NONE when the pool is full (counted in dropped_adds) or the spawn is not physical: a number
 * that is not finite or outside the limits above, no mass, a negative drag or friction, restitution
 * outside 0..1, a capsule shorter than its diameter */
BodyId bodies_add(Bodies *b, const BodySpawn *spawn);
void bodies_remove(Bodies *b, BodyId id);

/* one fixed step: clears the impact list, moves every awake body, refills the list */
void bodies_step(Bodies *b, const BodySurroundings *around, float dt_s);

/* Both wake the body. False, and nothing changed, when it would then move faster than
 * BODIES_MAX_SPEED_MPS or its speed would not be a number. */
bool bodies_apply_impulse(Bodies *b, BodyId id, Vec3 impulse_ns); /* at the centre */
bool bodies_set_velocity(Bodies *b, BodyId id, Vec3 vel_mps);

/* A kinematic body goes from `from` to `to` in the next step, and what it meets feels that speed
 * and its mass. Where it is afterwards, and how fast, is what the blows and pushes left of that:
 * its owner may go on from there or carry it on as if nothing had been. */
void bodies_carry(Bodies *b, BodyId id, Vec3 from, Vec3 to, float dt_s);
/* Back on its way to where it was at `share` (0..1) of its last step: for one that was struck
 * there. */
void bodies_put_back(Bodies *b, BodyId id, float share);
/* wakes all that sleeps within radius_m of `at`, at any height: for whoever takes away
 * what it may lie on. Not needed for a collider: the bodies notice that themselves. */
void bodies_wake_near(Bodies *b, Vec2 at, float radius_m);

Vec3 bodies_pos_at(const Bodies *b, BodyId id, float alpha); /* alpha 0 = previous step, 1 = now */
/* every body in the pool but `without` (BODY_NONE: all), sleeping ones too; at most `max`. Returns
 * how many it wrote. */
int32_t bodies_proxies(const Bodies *b, BodyProxy *out, int32_t max, BodyId without);
uint32_t bodies_hash(const Bodies *b); /* all that decides the steps and adds to come */

static inline bool bodies_is_grounded(const Bodies *b, BodyId id) {
    return (b->flags[id] & BODY_GROUNDED) != 0;
}
#endif
