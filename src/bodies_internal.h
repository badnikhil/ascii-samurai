/* bodies_internal: what the files of the body pool share: bodies.c (the pool), bodies_meet.c and
 * bodies_contacts.c (bodies and colliders that touch or will hit) and bodies_step.c (one body's
 * way through a step). Nobody else includes it. */
#ifndef BODIES_INTERNAL_H
#define BODIES_INTERNAL_H
#include <math.h>

#include "bodies.h"
#include "physics_constants.h"

/* PERF: the step is compiled twice from one source, by inlining all of it into two callers:
 * body_step, where the compiler knows that nothing is near and only gravity acts, and body_advance
 * for a body with company. As one function a stone alone paid 17 ns a step for tests it never
 * needs: 200 on the ground cost 29 us instead of 23. */
#define STEP_INLINE static inline __attribute__((always_inline))

#define DRILL_PATCH_FACTOR (2.0f / 3.0f) /* torque of a friction disc of radius a: 2/3 mu N a */

#define MAX_CONTACTS_PER_STEP 4
#define PATH_POINTS (MAX_CONTACTS_PER_STEP + 2)

typedef struct { /* where the rest of a step takes a body: straight from point to point, with a
                    point wherever it meets the ground or a collider */
    int32_t count;
    float at_s[PATH_POINTS]; /* the time in the step */
    Vec3 pos[PATH_POINTS];
} BodyPath;

typedef struct { /* one body's working copy for the length of its step */
    BodyId id;
    Vec3 pos, vel, spin;
    float radius_m, drag_per_m, roll_factor, restitution, friction;
    bool grounded;
    bool near_collider;
    bool pushed;
    Vec3 accel;     /* when pushed: gravity and the push of whatever touches it */
    BodyPath *path; /* NULL, or where to note the way */
} BodyState;

typedef struct {
    Bodies *bodies;
    const Terrain *terrain;
    const SurfaceQuery *surface;
    const Colliders *colliders; /* NULL when there is nothing in them */
    float dt_s;
} StepContext;

typedef struct { /* what a body touches, with the pair's coefficients; `ground` and `material`
                    only when that is the terrain */
    TerrainSample ground;
    Vec3 normal;
    float restitution, friction, rolling_resistance;
    uint8_t material;
} Contact;

/* bodies.c */
void body_wake(Bodies *b, BodyId id);

/* bodies_step.c: flight, ground and colliders for a part of the step; for a body that is neither
 * kinematic nor asleep */
void body_advance(const StepContext *ctx, BodyId id, float duration_s);
/* the way body_advance would take it to the end of the step; changes nothing */
void body_foresee(const StepContext *ctx, BodyId id, BodyPath *out);
void body_carry_on(Bodies *b, BodyId id, float duration_s); /* the same for a kinematic one */
Contact body_ground_contact(const StepContext *ctx, BodyId id);

/* bodies_meet.c */
MUST_CHECK bool meetings_init(Bodies *b);
void meetings_shutdown(Bodies *b);
void meetings_forget(Bodies *b, BodyId id); /* its slot is about to become another body */
uint32_t meetings_hash(uint32_t hash, const Bodies *b); /* chained on to `hash` */
/* The start of a step: finds what touches and what will hit, gives the pushes and the impacts,
 * and marks the bodies whose own step has to know (BODY_STEP_FLAGS). */
void bodies_meet(const StepContext *ctx);
#endif
