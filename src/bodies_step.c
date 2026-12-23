/* the step of the body pool: flight, contact with the ground, bouncing off
 * colliders, rest. The pool itself is bodies.c; what lies against what, and the
 * collisions of bodies with each other, is bodies_meet.c. */
#include <assert.h>
#include <math.h>

#include "bodies_ground.h"
#include "bodies_internal.h"

#define MAX_SWEEP_SAMPLES 64    /* ground tests along one flight of a very fast body */
#define CLEAR_TEST_REACH_M 8.0f /* past this, sweeping the path is cheaper than the clear test */
#define CONTACT_GAP_M 1e-4f     /* an impact is placed at most this far above the ground */
#define MAX_REFINEMENTS 12
#define NO_CONTACT (-1.0f)
#define STILL_ENOUGH_MPS 1e-3f /* a gain per step: 0.06 m/s^2, a slope of 0.35 degrees */

/* After every step of the sanitizer build, not of the game: one body that is not a number spoils
 * all it touches, and nothing else would say so. */
#ifdef __OPTIMIZE__
#define CHECKS_EVERY_STATE false
#else
#define CHECKS_EVERY_STATE true
#endif

typedef struct { /* the most a body can move in a part of the step */
    float duration_s, distance_m;
} Reach;

typedef struct { /* a flight's gap to the ground at two times, open at the first, closed at the last
                  */
    float open_s, closed_s, open_m, closed_m;
} Bracket;

static void wake_all(Bodies *b);
static bool every_state_is_finite(const Bodies *b);
STEP_INLINE bool body_step(const StepContext *ctx, BodyId id);
static void step_in_company(const StepContext *ctx, BodyId id, float left_s);
static BodyState after_advance(const StepContext *ctx, BodyId id, float duration_s,
                               BodyPath *out_path);
static void fall_asleep(Bodies *b, BodyId id);
STEP_INLINE void count_stillness(const StepContext *ctx, const BodyState *s, float speed_sq_before);
STEP_INLINE void advance(const StepContext *ctx, BodyState *s, float duration_s);
STEP_INLINE BodyState body_load(const Bodies *b, BodyId id);
STEP_INLINE void body_store(Bodies *b, const BodyState *s);
STEP_INLINE float rest_speed_sq(const BodyState *s);
STEP_INLINE bool flies_clear(const Terrain *terrain, const BodyState *s, float reach_m);
STEP_INLINE void move_near_ground(const StepContext *ctx, BodyState *s, Reach reach);
STEP_INLINE void note_turn(const StepContext *ctx, const BodyState *s, float remaining_s);
static bool hits_collider(const StepContext *ctx, BodyState s, Vec3 to, ColliderHit *out);
static BodyState bounced_off(const StepContext *ctx, BodyState s, const ColliderHit *hit);
STEP_INLINE void apply_drag(BodyState *s, float speed_mps, float duration_s);
STEP_INLINE float first_contact_s(const BodyState *s, const Terrain *terrain, float duration_s,
                                  int32_t samples);
STEP_INLINE float last_open_s(const BodyState *s, const Terrain *terrain, Bracket gap);
STEP_INLINE float gap_after_m(const BodyState *s, const Terrain *terrain, float after_s);
STEP_INLINE Vec3 flight_pos(const BodyState *s, float after_s);
STEP_INLINE void fly(BodyState *s, float duration_s);
STEP_INLINE float touch_ground(const StepContext *ctx, BodyState *s, float remaining_s);
STEP_INLINE Contact contact_under(const StepContext *ctx, const BodyState *s);
STEP_INLINE void hit_ground(const StepContext *ctx, BodyState *s, const Contact *c,
                            float restitution);
static BodyState stayed_among_colliders(const StepContext *ctx, BodyState s, Contact c,
                                        float *remaining_s);

void bodies_step(Bodies *b, const BodySurroundings *around, float dt_s) {
    assert(b && around && around->terrain && around->surface);
    bool any_collider = around->colliders && around->colliders->count > 0;
    StepContext ctx = { b, around->terrain, around->surface,
                        any_collider ? around->colliders : NULL, dt_s };
    b->impact_count = 0;
    if (around->colliders && around->colliders->changes != b->seen_changes) {
        b->seen_changes = around->colliders->changes;
        wake_all(b);
    }
    if (any_collider || (b->meet && b->count > 1)) {
        bodies_meet(&ctx);
    }
    int32_t still_awake = 0;
    for (int32_t k = 0; k < b->awake_count; k++) {
        BodyId id = b->awake[k];
        if (body_step(&ctx, id)) {
            b->awake[still_awake++] = id;
        }
    }
    b->awake_count = still_awake;
    if (CHECKS_EVERY_STATE) {
        assert(every_state_is_finite(b));
    }
}

/* ponytail: all, not only those near the change; look near it when colliders come and go for
 * minutes on end (a burning grove) and many stones lie about */
static void wake_all(Bodies *b) {
    for (BodyId id = 0; id < b->slot_end; id++) {
        if (b->flags[id] & BODY_ASLEEP) {
            body_wake(b, id);
        }
    }
}

static bool every_state_is_finite(const Bodies *b) {
    float sum = 0;
    for (BodyId id = 0; id < b->slot_end; id++) {
        if (b->flags[id] & BODY_ALIVE) { /* not a number or infinite in any makes it so in all */
            sum += 0 * (b->pos_x[id] + b->pos_y[id] + b->pos_z[id] + b->vel_x[id] + b->vel_y[id] +
                        b->vel_z[id] + b->spin_x[id] + b->spin_y[id] + b->spin_z[id]);
        }
    }
    return sum == 0;
}

/* false when the body went to sleep and leaves the awake list */
STEP_INLINE bool body_step(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    float left_s = ctx->dt_s;
    if (b->flags[id] & BODY_MET) {
        left_s -= b->spent_s[id];
    } else {
        b->prev_x[id] = b->pos_x[id];
        b->prev_y[id] = b->pos_y[id];
        b->prev_z[id] = b->pos_z[id];
    }
    if (b->flags[id] & BODY_KINEMATIC) {
        body_carry_on(b, id, left_s);
        b->flags[id] &= (uint8_t)~BODY_STEP_FLAGS;
        return true;
    }
    if (b->still_s[id] >= BODIES_SLEEP_AFTER_S) {
        fall_asleep(b, id);
        return false;
    }
    if (b->flags[id] & BODY_STEP_FLAGS) {
        step_in_company(ctx, id, left_s);
        return true;
    }
    BodyState s = body_load(b, id);
    float speed_sq_before = rest_speed_sq(&s);
    advance(ctx, &s, left_s);
    body_store(b, &s);
    count_stillness(ctx, &s, speed_sq_before);
    return true;
}

/* The pushes on a body that lies against others are found to a small error, which must not keep it
 * awake: what counts as gathering speed is more than that. */
static void step_in_company(const StepContext *ctx, BodyId id, float left_s) {
    BodyState before = body_load(ctx->bodies, id);
    float still_mps = sqrtf(rest_speed_sq(&before)) + STILL_ENOUGH_MPS;
    body_advance(ctx, id, left_s);
    ctx->bodies->flags[id] &= (uint8_t)~BODY_STEP_FLAGS;
    BodyState after = body_load(ctx->bodies, id);
    count_stillness(ctx, &after, still_mps * still_mps);
}

void body_advance(const StepContext *ctx, BodyId id, float duration_s) {
    if (duration_s > 0) {
        BodyState s = after_advance(ctx, id, duration_s, NULL);
        body_store(ctx->bodies, &s);
    }
}

void body_foresee(const StepContext *ctx, BodyId id, BodyPath *out) {
    Bodies *b = ctx->bodies;
    int32_t impact_count = b->impact_count, dropped_impacts = b->dropped_impacts;
    float spent_s = b->flags[id] & BODY_MET ? b->spent_s[id] : 0;
    *out = (BodyPath){ 1, { spent_s }, { { b->pos_x[id], b->pos_y[id], b->pos_z[id] } } };
    BodyState end = after_advance(ctx, id, ctx->dt_s - spent_s, out);
    out->at_s[out->count] = ctx->dt_s;
    out->pos[out->count++] = end.pos;
    b->impact_count = impact_count;
    b->dropped_impacts = dropped_impacts;
}

/* a body in company: pushed, near a collider, or with a path to be noted */
static BodyState after_advance(const StepContext *ctx, BodyId id, float duration_s,
                               BodyPath *out_path) {
    const Bodies *b = ctx->bodies;
    BodyState s = body_load(b, id);
    s.path = out_path;
    s.near_collider = (b->flags[id] & BODY_NEAR_COLLIDER) != 0;
    s.pushed = (b->flags[id] & BODY_MET) != 0;
    if (s.pushed) {
        s.accel = (Vec3){ b->push_x[id], b->push_y[id], b->push_z[id] - GRAVITY_MPS2 };
    }
    advance(ctx, &s, duration_s);
    return s;
}

void body_carry_on(Bodies *b, BodyId id, float duration_s) {
    b->pos_x[id] += b->vel_x[id] * duration_s;
    b->pos_y[id] += b->vel_y[id] * duration_s;
    b->pos_z[id] += b->vel_z[id] * duration_s;
}

Contact body_ground_contact(const StepContext *ctx, BodyId id) {
    BodyState s = body_load(ctx->bodies, id);
    return contact_under(ctx, &s);
}

/* Drag is split around the motion (half before, half after), which keeps the
 * step second-order and leaves the drag-free flight exact. */
STEP_INLINE void advance(const StepContext *ctx, BodyState *s, float duration_s) {
    float speed_mps = vec3_len(s->vel);
    float pull_mps2 = GRAVITY_MPS2;
    if (s->pushed) {
        pull_mps2 = vec3_len(s->accel);
    }
    float reach_m = (speed_mps + pull_mps2 * duration_s) * duration_s;
    apply_drag(s, speed_mps, 0.5f * duration_s);
    if (!s->near_collider && flies_clear(ctx->terrain, s, reach_m)) {
        fly(s, duration_s);
    } else {
        move_near_ground(ctx, s, (Reach){ duration_s, reach_m });
    }
    apply_drag(s, vec3_len(s->vel), 0.5f * duration_s);
}

static void fall_asleep(Bodies *b, BodyId id) {
    b->vel_x[id] = b->vel_y[id] = b->vel_z[id] = 0;
    b->spin_x[id] = b->spin_y[id] = b->spin_z[id] = 0;
    b->flags[id] = (uint8_t)((b->flags[id] & ~BODY_STEP_FLAGS) | BODY_ASLEEP);
}

/* only steps that do not speed the body up count towards sleep: one that keeps
 * gathering speed is leaving rest, however slow it still is. In the air gravity
 * alone makes a body faster than the sleep speed within a step. */
STEP_INLINE void count_stillness(const StepContext *ctx, const BodyState *s,
                                 float speed_sq_before) {
    float *still_s = &ctx->bodies->still_s[s->id], speed_sq = rest_speed_sq(s);
    if (speed_sq >= BODIES_SLEEP_SPEED_MPS * BODIES_SLEEP_SPEED_MPS) {
        *still_s = 0;
    } else if (speed_sq <= speed_sq_before) {
        *still_s += ctx->dt_s;
    }
}

STEP_INLINE BodyState body_load(const Bodies *b, BodyId id) {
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

STEP_INLINE void body_store(Bodies *b, const BodyState *s) {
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

/* the square of the faster of the centre and the rim: zero only when nothing moves */
STEP_INLINE float rest_speed_sq(const BodyState *s) {
    float rim_sq = vec3_dot(s->spin, s->spin) * s->radius_m * s->radius_m;
    return fmaxf(vec3_dot(s->vel, s->vel), rim_sq);
}

/* true when an airborne body is higher than everything it could reach this
 * step, so its flight needs no ground test at all.
 * PERF: a flying stone costs 35 instead of 180 ns per step (make bench) */
STEP_INLINE bool flies_clear(const Terrain *terrain, const BodyState *s, float reach_m) {
    return !s->grounded && reach_m < CLEAR_TEST_REACH_M &&
           s->pos.z - s->radius_m - reach_m >
               terrain_highest_within(terrain, s->pos.x, s->pos.y, reach_m);
}

/* fly to the next contact, bounce, and again, until the step is used up or
 * the body stays on the ground for the rest of it. A body that is still
 * bouncing after the last allowed contact waits there for the next step: no
 * part of a flight goes untested. The path is tested once per radius of travel. */
STEP_INLINE void move_near_ground(const StepContext *ctx, BodyState *s, Reach reach) {
    float remaining_s = reach.duration_s;
    float radii = reach.distance_m / s->radius_m;
    for (int32_t i = 0; i < MAX_CONTACTS_PER_STEP && remaining_s > 0; i++) {
        float radii_left = radii * remaining_s / reach.duration_s;
        int32_t samples = (int32_t)clampf(ceilf(radii_left), 1, MAX_SWEEP_SAMPLES);
        float contact_s = first_contact_s(s, ctx->terrain, remaining_s, samples);
        bool lands = contact_s != NO_CONTACT;
        float flight_s = lands ? contact_s : remaining_s;
        ColliderHit hit;
        if (s->near_collider && hits_collider(ctx, *s, flight_pos(s, flight_s), &hit)) {
            fly(s, hit.share * flight_s);
            remaining_s -= hit.share * flight_s;
            *s = bounced_off(ctx, *s, &hit);
            note_turn(ctx, s, remaining_s);
            continue;
        }
        fly(s, flight_s);
        if (!lands) {
            return;
        }
        note_turn(ctx, s, remaining_s - flight_s);
        remaining_s = touch_ground(ctx, s, remaining_s - flight_s);
        if (remaining_s > 0) {
            note_turn(ctx, s, remaining_s);
        }
    }
}

STEP_INLINE void note_turn(const StepContext *ctx, const BodyState *s, float remaining_s) {
    BodyPath *path = s->path;
    float at_s = ctx->dt_s - remaining_s;
    if (path && path->count < PATH_POINTS - 1 && at_s > path->at_s[path->count - 1]) {
        path->at_s[path->count] = at_s;
        path->pos[path->count++] = s->pos;
    }
}

/* PERF: this and the next take and return the state by value: a pointer to it would keep the
 * state of every body in memory, also where the call can never happen (3 ns a body) */
static bool hits_collider(const StepContext *ctx, BodyState s, Vec3 to, ColliderHit *out) {
    ShapePath path = { s.pos, vec3_sub(to, s.pos), s.radius_m };
    return colliders_sweep(ctx->colliders, &path, ctx->bodies->shaft_m[s.id], out);
}

static BodyState bounced_off(const StepContext *ctx, BodyState s, const ColliderHit *hit) {
    const SurfaceProps *surface = &colliders_get(ctx->colliders, hit->id)->surface;
    Contact c = { .normal = hit->normal,
                  .restitution = fminf(s.restitution, surface->restitution),
                  .friction = fminf(s.friction, surface->friction),
                  .rolling_resistance = surface->rolling_resistance };
    float rebound_mps = -vec3_dot(s.vel, c.normal) * c.restitution;
    contact_impulse(&s, &c, rebound_mps > BODIES_REST_SPEED_MPS ? c.restitution : 0);
    return s;
}

/* the exact solution of dv/dt = -k |v| v over the interval: it can only slow
 * the body, whatever k and the interval are */
STEP_INLINE void apply_drag(BodyState *s, float speed_mps, float duration_s) {
    s->vel = vec3_scale(s->vel, 1 / (1 + s->drag_per_m * speed_mps * duration_s));
}

/* when the flight path first reaches the ground within the interval, or
 * NO_CONTACT. The path is tested at `samples` evenly spaced times. */
STEP_INLINE float first_contact_s(const BodyState *s, const Terrain *terrain, float duration_s,
                                  int32_t samples) {
    Bracket gap = { 0 };
    for (int32_t k = 1; k <= samples; k++) {
        gap.closed_s = duration_s * (float)k / (float)samples;
        gap.closed_m = gap_after_m(s, terrain, gap.closed_s);
        if (gap.closed_m <= 0) {
            if (k == 1) {
                gap.open_m = s->grounded ? 0 : gap_after_m(s, terrain, 0);
            }
            return last_open_s(s, terrain, gap);
        }
        gap.open_s = gap.closed_s;
        gap.open_m = gap.closed_m;
    }
    return NO_CONTACT;
}

/* the crossing inside the bracket, from the side above the ground, so a body
 * is never put under it. False position, with the end that stays put twice
 * running counted half (the Illinois rule), which keeps both ends moving. */
STEP_INLINE float last_open_s(const BodyState *s, const Terrain *terrain, Bracket gap) {
    float open_weight_m = gap.open_m, closed_weight_m = gap.closed_m;
    int32_t last_moved = 0;
    for (int32_t i = 0; i < MAX_REFINEMENTS && gap.open_m > CONTACT_GAP_M; i++) {
        float share = open_weight_m / (open_weight_m - closed_weight_m);
        float at_s = gap.open_s + (gap.closed_s - gap.open_s) * share;
        float at_m = gap_after_m(s, terrain, at_s);
        if (at_m >= 0) {
            gap.open_s = at_s;
            gap.open_m = open_weight_m = at_m;
            closed_weight_m *= last_moved > 0 ? 0.5f : 1;
            last_moved = 1;
        } else {
            gap.closed_s = at_s;
            closed_weight_m = at_m;
            open_weight_m *= last_moved < 0 ? 0.5f : 1;
            last_moved = -1;
        }
    }
    return gap.open_s;
}

/* The height of the body's lowest point over the ground under its centre,
 * `after_s` into the flight; negative when it has sunk in. So a body rests on
 * the ground raised by its radius, a surface without steps wherever the ground
 * has none. ponytail: a sphere on a slope is really held at right angles to
 * it, which is radius * (1 / cos - 1) higher (2 cm for a 5 cm stone at 45
 * degrees), but measured that way it would have to jump up to pass a convex
 * edge; the exact shape is the ground dilated by the sphere. */
STEP_INLINE float gap_after_m(const BodyState *s, const Terrain *terrain, float after_s) {
    Vec3 pos = flight_pos(s, after_s);
    return pos.z - terrain_height(terrain, pos.x, pos.y) - s->radius_m;
}

STEP_INLINE Vec3 flight_pos(const BodyState *s, float after_s) {
    Vec3 pos = vec3_add(s->pos, vec3_scale(s->vel, after_s));
    return accelerated(s, pos, 0.5f * after_s * after_s);
}

STEP_INLINE void fly(BodyState *s, float duration_s) {
    if (duration_s > 0) {
        s->pos = flight_pos(s, duration_s);
        s->vel = accelerated(s, s->vel, duration_s);
        s->grounded = false;
    }
}

/* the body has reached the ground with `remaining_s` of the step left: it
 * bounces, and the caller flies it on, or it stays in contact for the rest or
 * until it meets a collider. Returns what is left of the step then.
 * A landing too soft to bounce or to report needs no impulse of its own: the
 * contact that follows takes out whatever approach is left. */
STEP_INLINE float touch_ground(const StepContext *ctx, BodyState *s, float remaining_s) {
    Contact c = contact_under(ctx, s);
    float approach_mps = -vec3_dot(s->vel, c.normal);
    bool bounces = c.restitution * approach_mps > BODIES_REST_SPEED_MPS;
    if (approach_mps > BODIES_REST_SPEED_MPS) {
        hit_ground(ctx, s, &c, bounces ? c.restitution : 0);
    }
    if (bounces) {
        s->grounded = false;
        return remaining_s;
    }
    if (s->near_collider) {
        *s = stayed_among_colliders(ctx, *s, c, &remaining_s);
        return remaining_s;
    }
    stay_on_ground(ctx, s, &c, remaining_s);
    return 0;
}

/* the ground decides the way, so it is walked once to see where it leads, and when a collider
 * stands on it once more, only that far */
static BodyState stayed_among_colliders(const StepContext *ctx, BodyState s, Contact c,
                                        float *remaining_s) {
    s.pos.z = (float)(c.ground.height_m + (double)s.radius_m);
    BodyState start = s;
    stay_on_ground(ctx, &s, &c, *remaining_s);
    ColliderHit hit;
    if (!hits_collider(ctx, start, s.pos, &hit)) {
        *remaining_s = 0;
        return s;
    }
    stay_on_ground(ctx, &start, &c, hit.share * *remaining_s);
    *remaining_s *= 1 - hit.share;
    return bounced_off(ctx, start, &hit);
}

STEP_INLINE Contact contact_under(const StepContext *ctx, const BodyState *s) {
    TerrainSample ground = terrain_sample(ctx->terrain, s->pos.x, s->pos.y);
    uint8_t material = surface_material_at(ctx->surface, s->pos.x, s->pos.y);
    const SurfaceProps *props = &ctx->surface->materials[material];
    return (Contact){ .ground = ground,
                      .normal = normal_of(&ground),
                      .restitution = fminf(s->restitution, props->restitution),
                      .friction = fminf(s->friction, props->friction),
                      .rolling_resistance = props->rolling_resistance,
                      .material = material };
}

/* an impact worth reporting: the impulse, and the event with what it cost */
STEP_INLINE void hit_ground(const StepContext *ctx, BodyState *s, const Contact *c,
                            float restitution) {
    Bodies *b = ctx->bodies;
    float approach_mps = -vec3_dot(s->vel, c->normal), energy_before = kinetic_energy_j_per_kg(s);
    contact_impulse(s, c, restitution);
    if (b->impact_count == BODIES_IMPACT_CAPACITY) {
        b->dropped_impacts++;
        return;
    }
    float lost_j_per_kg = energy_before - kinetic_energy_j_per_kg(s);
    b->impacts[b->impact_count++] =
        (GroundImpact){ .body = s->id,
                        .pos = { s->pos.x, s->pos.y, (float)c->ground.height_m },
                        .normal_speed_mps = approach_mps,
                        .energy_j = lost_j_per_kg * b->mass_kg[s->id],
                        .material = c->material };
}
