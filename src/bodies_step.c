/* the step of the body pool: flight, contact with the ground, rest. The pool
 * itself is bodies.c. */
#include <assert.h>
#include <math.h>

#include "bodies.h"
#include "vec.h"
#include "world.h"

#define DRILL_PATCH_FACTOR (2.0f / 3.0f) /* torque of a friction disc of radius a: 2/3 mu N a */
#define MAX_SWEEP_SAMPLES 64             /* ground tests along one flight of a very fast body */
#define MAX_CONTACTS_PER_STEP 4
#define CLEAR_TEST_REACH_M 8.0f /* past this, sweeping the path is cheaper than the clear test */
#define CONTACT_GAP_M 1e-4f     /* an impact is placed at most this far above the ground */
#define MAX_REFINEMENTS 12
#define CREASE_MIN_BEND 1e-3f /* slopes closer than this (0.06 degrees) are one plane */
#define NO_CONTACT (-1.0f)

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
    float dt_s;
} StepContext;

typedef struct { /* the ground where a body touches it, with the pair's coefficients */
    TerrainSample ground;
    Vec3 normal;
    float restitution, friction, rolling_resistance;
    uint8_t material;
} Contact;

typedef struct { /* one move along the ground */
    const Terrain *terrain;
    float duration_s;
} Move;

typedef struct { /* a flight's gap to the ground at two times, open at the first, closed at the last
                  */
    float open_s, closed_s, open_m, closed_m;
} Bracket;

typedef struct { /* motion in the contact plane, m/s */
    Vec3 slide;  /* the centre's velocity */
    Vec3 roll;   /* the velocity the centre would have if it rolled with the present spin */
} Tangent;

/* PERF: `inline` on the helpers of one body's step is measured: gcc -O2 calls most of them
 * otherwise, and 200 stones on the ground cost 35 us a step instead of 24 (make bench) */
static bool body_step(const StepContext *ctx, BodyId id);
static void move_kinematic(Bodies *b, BodyId id, float dt_s);
static void fall_asleep(Bodies *b, BodyId id);
static inline void count_stillness(const StepContext *ctx, const BodyState *s,
                                   float speed_sq_before);
static inline BodyState body_load(const Bodies *b, BodyId id);
static inline void body_store(Bodies *b, const BodyState *s);
static inline float rest_speed_sq(const BodyState *s);
static inline bool flies_clear(const Terrain *terrain, const BodyState *s, float reach_m);
static inline void move_near_ground(const StepContext *ctx, BodyState *s, float reach_m);
static inline void apply_drag(BodyState *s, float speed_mps, float duration_s);
static inline float first_contact_s(const BodyState *s, const Terrain *terrain, float duration_s,
                                    int32_t samples);
static float last_open_s(const BodyState *s, const Terrain *terrain, Bracket gap);
static inline float gap_after_m(const BodyState *s, const Terrain *terrain, float after_s);
static inline Vec3 flight_pos(const BodyState *s, float after_s);
static inline void fly(BodyState *s, float duration_s);
static inline void touch_ground(const StepContext *ctx, BodyState *s, float remaining_s);
static inline Contact contact_under(const StepContext *ctx, const BodyState *s);
static inline Vec3 normal_of(const TerrainSample *ground);
static void hit_ground(const StepContext *ctx, BodyState *s, const Contact *c, float restitution);
static void record_impact(Bodies *b, const GroundImpact *impact);
static inline void stay_on_ground(const StepContext *ctx, BodyState *s, const Contact *c,
                                  float duration_s);
static inline float move_along_plane(BodyState *s, const Contact *c, const Move *move,
                                     TerrainSample *out_end);
static inline bool slopes_differ(const TerrainSample *a, const TerrainSample *b);
static bool is_held_in_crease(const BodyState *s, float climb_m, Vec3 crease);
static float move_along_crease(BodyState *s, const Contact *c, const Move *move, Vec3 crease);
static inline void contact_impulse(BodyState *s, const Contact *c, float restitution);
static inline Tangent friction_response(Tangent before, float roll_factor, float grip_mps,
                                        float roll_drag_mps);
static inline bool pay_for_climb(BodyState *s, float climb_m);
static inline float kinetic_energy_j_per_kg(const BodyState *s);
static inline Vec3 shortened(Vec3 v, float by);

void bodies_step(Bodies *b, const Terrain *terrain, const SurfaceQuery *surface, float dt_s) {
    assert(b && terrain && surface);
    StepContext ctx = { b, terrain, surface, dt_s };
    b->impact_count = 0;
    int32_t still_awake = 0;
    for (int32_t k = 0; k < b->awake_count; k++) {
        BodyId id = b->awake[k];
        if (body_step(&ctx, id)) {
            b->awake[still_awake++] = id;
        }
    }
    b->awake_count = still_awake;
}

/* false when the body went to sleep and leaves the awake list. Drag is split
 * around the motion (half before, half after), which keeps the step
 * second-order and leaves the drag-free flight exact. */
static bool body_step(const StepContext *ctx, BodyId id) {
    Bodies *b = ctx->bodies;
    float dt_s = ctx->dt_s;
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
    float speed_sq_before = rest_speed_sq(&s);
    float speed_mps = vec3_len(s.vel);
    float reach_m = (speed_mps + GRAVITY_MPS2 * dt_s) * dt_s; /* the most it can move */
    apply_drag(&s, speed_mps, 0.5f * dt_s);
    if (flies_clear(ctx->terrain, &s, reach_m)) {
        fly(&s, dt_s);
    } else {
        move_near_ground(ctx, &s, reach_m);
    }
    apply_drag(&s, vec3_len(s.vel), 0.5f * dt_s);
    body_store(b, &s);
    count_stillness(ctx, &s, speed_sq_before);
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

/* only steps that do not speed the body up count towards sleep: one that keeps
 * gathering speed is leaving rest, however slow it still is */
static inline void count_stillness(const StepContext *ctx, const BodyState *s,
                                   float speed_sq_before) {
    float *still_s = &ctx->bodies->still_s[s->id], speed_sq = rest_speed_sq(s);
    if (!s->grounded || speed_sq >= BODIES_SLEEP_SPEED_MPS * BODIES_SLEEP_SPEED_MPS) {
        *still_s = 0;
    } else if (speed_sq <= speed_sq_before) {
        *still_s += ctx->dt_s;
    }
}

static inline BodyState body_load(const Bodies *b, BodyId id) {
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

static inline void body_store(Bodies *b, const BodyState *s) {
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
static inline float rest_speed_sq(const BodyState *s) {
    float rim_sq = vec3_dot(s->spin, s->spin) * s->radius_m * s->radius_m;
    return fmaxf(vec3_dot(s->vel, s->vel), rim_sq);
}

/* true when an airborne body is higher than everything it could reach this
 * step, so its flight needs no ground test at all.
 * PERF: a flying stone costs 65 instead of 500 ns per step (make bench) */
static inline bool flies_clear(const Terrain *terrain, const BodyState *s, float reach_m) {
    return !s->grounded && reach_m < CLEAR_TEST_REACH_M &&
           s->pos.z - s->radius_m - reach_m >
               terrain_highest_within(terrain, s->pos.x, s->pos.y, reach_m);
}

/* fly to the next contact, bounce, and again, until the step is used up or
 * the body stays on the ground for the rest of it. A body that is still
 * bouncing after the last allowed contact waits there for the next step: no
 * part of a flight goes untested. The path is tested once per radius of travel. */
static inline void move_near_ground(const StepContext *ctx, BodyState *s, float reach_m) {
    float remaining_s = ctx->dt_s;
    float radii = reach_m / s->radius_m;
    for (int32_t i = 0; i < MAX_CONTACTS_PER_STEP && remaining_s > 0; i++) {
        float radii_left = radii * remaining_s / ctx->dt_s;
        int32_t samples = (int32_t)clampf(ceilf(radii_left), 1, MAX_SWEEP_SAMPLES);
        float contact_s = first_contact_s(s, ctx->terrain, remaining_s, samples);
        if (contact_s == NO_CONTACT) {
            fly(s, remaining_s);
            return;
        }
        fly(s, contact_s);
        remaining_s -= contact_s;
        touch_ground(ctx, s, remaining_s);
        if (s->grounded) {
            return;
        }
    }
}

/* the exact solution of dv/dt = -k |v| v over the interval: it can only slow
 * the body, whatever k and the interval are */
static inline void apply_drag(BodyState *s, float speed_mps, float duration_s) {
    s->vel = vec3_scale(s->vel, 1 / (1 + s->drag_per_m * speed_mps * duration_s));
}

/* when the flight path first reaches the ground within the interval, or
 * NO_CONTACT. The path is tested at `samples` evenly spaced times. */
static inline float first_contact_s(const BodyState *s, const Terrain *terrain, float duration_s,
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
static float last_open_s(const BodyState *s, const Terrain *terrain, Bracket gap) {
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
static inline float gap_after_m(const BodyState *s, const Terrain *terrain, float after_s) {
    Vec3 pos = flight_pos(s, after_s);
    return pos.z - terrain_height(terrain, pos.x, pos.y) - s->radius_m;
}

static inline Vec3 flight_pos(const BodyState *s, float after_s) {
    Vec3 pos = vec3_add(s->pos, vec3_scale(s->vel, after_s));
    pos.z -= 0.5f * GRAVITY_MPS2 * after_s * after_s;
    return pos;
}

static inline void fly(BodyState *s, float duration_s) {
    if (duration_s > 0) {
        s->pos = flight_pos(s, duration_s);
        s->vel.z -= GRAVITY_MPS2 * duration_s;
        s->grounded = false;
    }
}

/* the body has reached the ground with `remaining_s` of the step left: it
 * bounces, and the caller flies it on, or it stays in contact for the rest.
 * A landing too soft to bounce or to report needs no impulse of its own: the
 * contact that follows takes out whatever approach is left. */
static inline void touch_ground(const StepContext *ctx, BodyState *s, float remaining_s) {
    Contact c = contact_under(ctx, s);
    float approach_mps = -vec3_dot(s->vel, c.normal);
    bool bounces = c.restitution * approach_mps > BODIES_REST_SPEED_MPS;
    if (approach_mps > BODIES_REST_SPEED_MPS) {
        hit_ground(ctx, s, &c, bounces ? c.restitution : 0);
    }
    if (bounces) {
        s->grounded = false;
    } else {
        stay_on_ground(ctx, s, &c, remaining_s);
    }
}

static inline Contact contact_under(const StepContext *ctx, const BodyState *s) {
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

static inline Vec3 normal_of(const TerrainSample *ground) {
    float up = 1 / sqrtf(1 + ground->slope_x * ground->slope_x + ground->slope_y * ground->slope_y);
    return (Vec3){ -ground->slope_x * up, -ground->slope_y * up, up };
}

/* an impact worth reporting: the impulse, and the event with what it cost */
static void hit_ground(const StepContext *ctx, BodyState *s, const Contact *c, float restitution) {
    float approach_mps = -vec3_dot(s->vel, c->normal);
    float energy_before = kinetic_energy_j_per_kg(s);
    contact_impulse(s, c, restitution);
    float lost_j_per_kg = energy_before - kinetic_energy_j_per_kg(s);
    GroundImpact impact = { .body = s->id,
                            .pos = { s->pos.x, s->pos.y, (float)c->ground.height_m },
                            .normal_speed_mps = approach_mps,
                            .energy_j = lost_j_per_kg * ctx->bodies->mass_kg[s->id],
                            .material = c->material };
    record_impact(ctx->bodies, &impact);
}

static void record_impact(Bodies *b, const GroundImpact *impact) {
    if (b->impact_count == BODIES_IMPACT_CAPACITY) {
        b->dropped_impacts++;
        return;
    }
    b->impacts[b->impact_count++] = *impact;
}

/* Resting, sliding or rolling for `duration_s`. Where the ground bends away
 * from the plane the body moved along, the height it gains or loses is paid
 * from, or returned to, its kinetic energy. Between two slopes that face each
 * other only the motion across the crease can pay for the way up the far one:
 * without enough of it the body is held in the crease and moves along that. */
static inline void stay_on_ground(const StepContext *ctx, BodyState *s, const Contact *c,
                                  float duration_s) {
    s->pos.z = (float)(c->ground.height_m + (double)s->radius_m);
    s->grounded = true;
    BodyState start = *s;
    Move move = { ctx->terrain, duration_s };
    TerrainSample end;
    float climb_m = move_along_plane(s, c, &move, &end);
    if (climb_m > 0 && slopes_differ(&c->ground, &end)) {
        Vec3 crease = vec3_cross(c->normal, normal_of(&end));
        if (is_held_in_crease(s, climb_m, crease)) {
            *s = start;
            climb_m = move_along_crease(s, c, &move, crease);
        }
    }
    if (!pay_for_climb(s, climb_m)) {
        *s = start;
        s->vel = s->spin = (Vec3){ 0, 0, 0 };
    }
}

/* Gravity acts, the ground answers with whatever normal and friction impulse
 * the contact needs, and the body moves with the mean of its velocity before
 * and after, which is exact for the constant acceleration of a plane. Then it
 * is put on the surface. Returns how much higher that is than the plane. */
static inline float move_along_plane(BodyState *s, const Contact *c, const Move *move,
                                     TerrainSample *out_end) {
    float approach_mps = fmaxf(0, -vec3_dot(s->vel, c->normal));
    Vec3 from = s->pos, vel_before = vec3_add(s->vel, vec3_scale(c->normal, approach_mps));
    s->vel.z -= GRAVITY_MPS2 * move->duration_s;
    contact_impulse(s, c, 0);
    s->pos = vec3_add(from, vec3_scale(vec3_add(vel_before, s->vel), 0.5f * move->duration_s));
    *out_end = terrain_sample(move->terrain, s->pos.x, s->pos.y);
    double along_plane_m = (double)c->ground.slope_x * (double)(s->pos.x - from.x) +
                           (double)c->ground.slope_y * (double)(s->pos.y - from.y);
    s->pos.z = (float)(out_end->height_m + (double)s->radius_m);
    return (float)(out_end->height_m - c->ground.height_m - along_plane_m);
}

static inline bool slopes_differ(const TerrainSample *a, const TerrainSample *b) {
    float dx = a->slope_x - b->slope_x, dy = a->slope_y - b->slope_y;
    return dx * dx + dy * dy > CREASE_MIN_BEND * CREASE_MIN_BEND;
}

/* `crease` is along the line the two slopes share, as long as the sine of the angle between them */
static bool is_held_in_crease(const BodyState *s, float climb_m, Vec3 crease) {
    float sine_sq = vec3_dot(crease, crease), speed_sq = vec3_dot(s->vel, s->vel);
    if (speed_sq == 0) {
        return false;
    }
    float along = vec3_dot(s->vel, crease);
    float share_across = 1 - along * along / (sine_sq * speed_sq);
    return GRAVITY_MPS2 * climb_m > share_across * kinetic_energy_j_per_kg(s);
}

/* along their shared line two slopes act as one plane that has the line's own tilt */
static float move_along_crease(BodyState *s, const Contact *c, const Move *move, Vec3 crease) {
    Vec3 line = vec3_norm(crease);
    Contact both = *c;
    both.normal = vec3_norm((Vec3){ -line.x * line.z, -line.y * line.z, 1 - line.z * line.z });
    both.ground.slope_x = -both.normal.x / both.normal.z;
    both.ground.slope_y = -both.normal.y / both.normal.z;
    Vec3 axle = vec3_cross(both.normal, line);
    s->vel = vec3_scale(line, vec3_dot(s->vel, line));
    s->spin = vec3_scale(axle, vec3_dot(s->spin, axle));
    TerrainSample end;
    return move_along_plane(s, &both, move, &end);
}

/* the ground's impulse on a body moving into it: the normal part reverses the
 * approach by `restitution`, the tangential part is friction at the contact
 * point, limited by Coulomb's law, and it is what makes a sphere spin */
static inline void contact_impulse(BodyState *s, const Contact *c, float restitution) {
    float normal_speed_mps = vec3_dot(s->vel, c->normal);
    if (normal_speed_mps >= 0) {
        return;
    }
    float normal_kick_mps = -(1 + restitution) * normal_speed_mps; /* impulse per kg */
    float spin_about_normal = vec3_dot(s->spin, c->normal);
    Tangent before = { vec3_sub(s->vel, vec3_scale(c->normal, normal_speed_mps)),
                       vec3_scale(vec3_cross(s->spin, c->normal), s->radius_m) };
    Tangent after = friction_response(before, s->roll_factor, c->friction * normal_kick_mps,
                                      c->rolling_resistance * normal_kick_mps);
    /* spin about the normal is slowed by friction over the contact patch, whose
     * radius is rolling_resistance * radius_m */
    float drill_rad_s = DRILL_PATCH_FACTOR * c->friction * c->rolling_resistance * s->roll_factor *
                        normal_kick_mps / s->radius_m;
    float spin_kept = fabsf(spin_about_normal) > drill_rad_s
                          ? spin_about_normal - copysignf(drill_rad_s, spin_about_normal)
                          : 0;
    s->vel = vec3_add(after.slide, vec3_scale(c->normal, -restitution * normal_speed_mps));
    s->spin = vec3_add(vec3_scale(c->normal, spin_kept),
                       vec3_scale(vec3_cross(c->normal, after.roll), 1 / s->radius_m));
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
static inline Tangent friction_response(Tangent before, float roll_factor, float grip_mps,
                                        float roll_drag_mps) {
    float share = 1 / (1 + roll_factor);
    Vec3 rolling = vec3_scale(vec3_add(vec3_scale(before.slide, roll_factor), before.roll), share);
    rolling = shortened(rolling, roll_factor * roll_drag_mps * share);
    Vec3 change = vec3_sub(rolling, before.slide);
    float change_mps = vec3_len(change);
    if (change_mps <= grip_mps) {
        return (Tangent){ rolling, rolling };
    }
    Vec3 kick = vec3_scale(change, grip_mps / change_mps);
    Vec3 roll = vec3_sub(before.roll, vec3_scale(kick, roll_factor));
    return (Tangent){ vec3_add(before.slide, kick), shortened(roll, roll_factor * roll_drag_mps) };
}

/* false, and the body stopped, when it has less kinetic energy than the climb costs */
static inline bool pay_for_climb(BodyState *s, float climb_m) {
    if (climb_m == 0) {
        return true;
    }
    float energy = kinetic_energy_j_per_kg(s), cost = GRAVITY_MPS2 * climb_m;
    bool affordable = energy > 0 && cost <= energy;
    float kept = affordable ? sqrtf(1 - cost / energy) : 0;
    s->vel = vec3_scale(s->vel, kept);
    s->spin = vec3_scale(s->spin, kept);
    return affordable;
}

/* translation plus rotation, with I = m r^2 / roll_factor */
static inline float kinetic_energy_j_per_kg(const BodyState *s) {
    float linear = 0.5f * vec3_dot(s->vel, s->vel);
    float rim_speed_sq = vec3_dot(s->spin, s->spin) * s->radius_m * s->radius_m;
    return s->roll_factor > 0 ? linear + 0.5f * rim_speed_sq / s->roll_factor : linear;
}

/* never reversed: zero when `by` is the whole length or more */
static inline Vec3 shortened(Vec3 v, float by) {
    float len = vec3_len(v);
    return len > by ? vec3_scale(v, 1 - by / len) : (Vec3){ 0, 0, 0 };
}
