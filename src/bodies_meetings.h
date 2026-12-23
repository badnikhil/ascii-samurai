/* bodies_meetings: what bodies_meet.c (the collisions) shares with
 * bodies_neighbours.c (who is near whom) and bodies_contacts.c (contacts that last). Nobody else
 * includes it. */
#ifndef BODIES_MEETINGS_H
#define BODIES_MEETINGS_H
#include <float.h>

#include "bodies_internal.h"

#define NEVER FLT_MAX
#define BODY_ROLLING_RESISTANCE                                      \
    0.01f /* between two bodies; not measured: hard on hard is small \
           */

typedef struct { /* two bodies near enough to meet in this step */
    BodyId a, b;
    float hit_s; /* the time in the step at which they do, or NEVER */
    bool is_stale;
    bool rests; /* the contact lasts, so they do not hit each other until one of them turns, ... */
    float rests_since_s; /* ... which is looked for from this time of the step on */
} Pair;

typedef struct { /* what an impulse needs to know of a body; all 0 = the world, which never moves */
    Vec3 vel, spin;
    float inv_mass, inv_inertia, radius_m;
    float inv_mass_up; /* 0 for a carried one: whoever carries it holds it up */
    bool listed;
    bool squeezed; /* deep in another: see mend_overlaps */
} Mover;

typedef struct { /* the change of a contact's impulses, on a; b gets the opposite */
    float press_ns;
    Vec3 friction_ns, roll_nms;
} Kick;

typedef struct { /* a contact between movers a and b */
    int32_t a, b;
    int32_t key; /* what is on the other side: a body, the ground or one of the colliders */
    Vec3 normal; /* out of b, unit */
    float gap_m, friction, rolling_resistance;
    float away_mps;             /* the normal speed the impulse has to reach */
    float press_ns;             /* the impulses so far: along the normal, ... */
    Vec3 friction_ns, roll_nms; /* ... across it, and against turning */
    bool is_ground;
} Touch;

typedef struct { /* what a contact carried in the last step: where the next one starts from */
    int32_t a, key;
    float press_ns;
    Vec3 friction_ns, roll_nms;
    int32_t next; /* of the same body a, or NONE */
} Load;

struct BodyMeetings {
    Pair *pairs;
    Touch *touches;
    Mover *movers;     /* per body, and the world as the last one */
    int32_t *involved; /* the bodies in `touches` */
    BodyPath *paths;   /* per body */
    Load *loads;
    int32_t *first_load; /* per body a */
    int32_t pair_count, pair_capacity, touch_count, touch_capacity, involved_count;
    int32_t load_count;
};

/* bodies_neighbours.c */
/* what a body's path may meet; again after everything that changes the path */
void neighbours_look_ahead(const StepContext *ctx, BodyId id);
void neighbours_list(const StepContext *ctx); /* fills `pairs`; wakes what a moving body touches */
/* a body that was struck at now_s: what slept against it wakes, and its new path may meet others */
void neighbours_rouse(const StepContext *ctx, BodyId id, float now_s);

/* bodies_contacts.c: contacts that last. Finds them, works out their pushes and hands these to
 * the bodies' own steps. */
void contacts_settle(const StepContext *ctx);
/* brings the contacts to their normal speeds and stops slip and rolling, as far as pushing and
 * friction can; changes the movers */
void contacts_relax(BodyMeetings *m, Touch *touches, int32_t count);
Touch contact_with_ground(const StepContext *ctx, BodyId id); /* of a grounded body */
Mover mover_of(const Bodies *b, BodyId id);
void mover_store(Bodies *b, BodyId id, const Mover *mover);
void body_mark_met(Bodies *b, BodyId id);

/* two upright capsules are as far apart as one's lower centre is from the other's axis, drawn
 * longer by the first one's shaft */
static inline Shape pair_shape(const Bodies *b, BodyId a, BodyId other) {
    return (Shape){ .radius_m = b->radius_m[a] + b->radius_m[other],
                    .z0 = -b->shaft_m[a],
                    .z1 = b->shaft_m[other],
                    .round_ends = true };
}

static inline Vec3 pair_offset(const Bodies *b, BodyId a, BodyId other) {
    return (Vec3){ b->pos_x[a] - b->pos_x[other], b->pos_y[a] - b->pos_y[other],
                   b->pos_z[a] - b->pos_z[other] };
}

static inline ShapeGap pair_gap(const Bodies *b, BodyId a, BodyId other) {
    Shape shape = pair_shape(b, a, other);
    return shape_gap(&shape, pair_offset(b, a, other));
}

static inline Vec3 velocity_of(const Bodies *b, BodyId id) {
    return (Vec3){ b->vel_x[id], b->vel_y[id], b->vel_z[id] };
}

static inline float speed_of(const Bodies *b, BodyId id) {
    return vec3_len(velocity_of(b, id));
}

static inline float approach_mps(const Bodies *b, const Pair *pair, Vec3 normal) {
    return -vec3_dot(vec3_sub(velocity_of(b, pair->a), velocity_of(b, pair->b)), normal);
}
#endif
