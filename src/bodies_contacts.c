/* bodies_contacts: contacts that last push for the whole step. Their impulses are found together
 * with gravity and the ground by relaxation (Gauss-Seidel: one contact after the other is brought
 * to rest, each clamped to push only and to Coulomb's cone), starting from what the contact
 * carried in the step before. They are handed to the body's own step as a constant acceleration,
 * so flight, slope and friction on the terrain stay with the one place that knows them.
 *
 * Every impulse only takes energy away; the little overlap that is left is moved apart, not
 * pushed. */
#include <assert.h>
#include <float.h>

#include "bodies_meetings.h"

#define MAX_RELAXATIONS 10
#define RELAXED_MPS 1e-5f
#define OVERLAP_KEPT_M 1e-4f       /* so a contact at rest does not come and go */
#define OVERLAP_MENDED 0.8f        /* of the rest, per step */
#define OVERLAP_ASLEEP_RADII 0.05f /* no body falls asleep deeper in another than this */
#define MENDED_RADII 0.2f          /* at most this much of a radius per step */
#define MENDING_LEGS 3             /* into a corner of two walls and along it */
#define STEPS_OVER 0.5f /* 30 degrees: what the hero does with balls of up to 7 cm radius */
#define NONE (-1)

static void touch_neighbours(const StepContext *ctx);
static void touch_colliders(const StepContext *ctx, BodyId id);
static ShapeGap way_out(const StepContext *ctx, BodyId id, const Shape *collider);
static void touch_ground(const StepContext *ctx);
static void add_touch(const StepContext *ctx, Touch touch);
static void involve(Bodies *b, int32_t mover);
static bool gives_way(const Bodies *b, int32_t mover);
static void start_from_last_step(BodyMeetings *m, Touch *t);
static void keep_for_next_step(BodyMeetings *m);
static void forget_loads(BodyMeetings *m);
static Vec3 at_most(Vec3 v, float limit);
static float press(BodyMeetings *m, Touch *t);
static Vec3 change_of(const Mover *mover, Vec3 push_ns, float lifts);
static void kick(BodyMeetings *m, const Touch *t, Kick by);
static void hand_over(const StepContext *ctx);
static void mend_overlaps(const StepContext *ctx);
static void make_room(const StepContext *ctx);
static void keep_awake(const StepContext *ctx, int32_t mover);
static void shift(const StepContext *ctx, BodyId id, Vec3 by);

/* contacts that last: first what little approach there is ends, then gravity acts for the whole
 * step and the contacts answer it */
void contacts_settle(const StepContext *ctx) {
    Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    m->touch_count = m->involved_count = 0;
    touch_neighbours(ctx);
    for (int32_t k = 0; ctx->colliders && k < b->awake_count; k++) {
        if (b->flags[b->awake[k]] & BODY_NEAR_COLLIDER) {
            touch_colliders(ctx, b->awake[k]);
        }
    }
    if (m->touch_count == 0) {
        forget_loads(m);
        return;
    }
    touch_ground(ctx);
    contacts_relax(m, m->touches, m->touch_count);
    for (int32_t i = 0; i < m->involved_count; i++) {
        BodyId id = m->involved[i];
        Mover *mover = &m->movers[id];
        mover_store(b, id, mover);
        mover->vel.z -= mover->inv_mass_up > 0 ? GRAVITY_MPS2 * ctx->dt_s : 0;
    }
    for (int32_t i = 0; i < m->touch_count; i++) {
        Touch *t = &m->touches[i];
        t->away_mps = t->gap_m > 0 ? -t->gap_m / ctx->dt_s : 0;
        t->press_ns = 0;
        t->friction_ns = t->roll_nms = (Vec3){ 0, 0, 0 };
        start_from_last_step(m, t);
    }
    contacts_relax(m, m->touches, m->touch_count);
    keep_for_next_step(m);
    hand_over(ctx);
    mend_overlaps(ctx);
    for (int32_t i = 0; i < m->involved_count; i++) {
        m->movers[m->involved[i]].listed = false;
    }
}

static void touch_neighbours(const StepContext *ctx) {
    const Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    for (int32_t i = 0; i < m->pair_count; i++) {
        Pair *p = &m->pairs[i];
        ShapeGap at = pair_gap(b, p->a, p->b);
        p->rests =
            at.gap_m <= BODIES_TOUCH_M && approach_mps(b, p, at.normal) <= BODIES_REST_SPEED_MPS;
        if (p->rests) {
            add_touch(ctx, (Touch){ .a = p->a,
                                    .b = p->b,
                                    .key = p->b,
                                    .normal = at.normal,
                                    .gap_m = at.gap_m,
                                    .friction = fminf(b->friction[p->a], b->friction[p->b]),
                                    .rolling_resistance = BODY_ROLLING_RESISTANCE });
        }
    }
}

/* a body that comes in fast is left to its own step, which bounces it off */
static void touch_colliders(const StepContext *ctx, BodyId id) {
    const Bodies *b = ctx->bodies;
    float x = b->pos_x[id], y = b->pos_y[id], r = b->radius_m[id] + BODIES_TOUCH_M;
    CellWalk walk = cell_walk(&ctx->colliders->grid, cell_span(x - r, y - r, x + r, y + r));
    for (ColliderId other; (other = cell_walk_next(&walk)) != CELL_GRID_NONE;) {
        const Collider *collider = colliders_get(ctx->colliders, other);
        ShapeGap at = way_out(ctx, id, &collider->shape);
        if (at.gap_m <= BODIES_TOUCH_M &&
            -vec3_dot(velocity_of(b, id), at.normal) <= BODIES_REST_SPEED_MPS) {
            add_touch(ctx, (Touch){ .a = id,
                                    .b = b->capacity,
                                    .key = b->capacity + 1 + other,
                                    .normal = at.normal,
                                    .gap_m = at.gap_m,
                                    .friction = fminf(b->friction[id], collider->surface.friction),
                                    .rolling_resistance = collider->surface.rolling_resistance });
        }
    }
}

/* The gap, and the nearest way out for a body deep inside, which is where a new collider may find
 * it: not downwards when there is no room for it between the collider and the ground. */
static ShapeGap way_out(const StepContext *ctx, BodyId id, const Shape *collider) {
    const Bodies *b = ctx->bodies;
    Vec3 at = { b->pos_x[id], b->pos_y[id], b->pos_z[id] };
    float r = b->radius_m[id];
    Shape shape = shape_lowered(*collider, b->shaft_m[id]);
    ShapeGap out = shape_gap(&shape, at);
    bool is_deep = out.gap_m < (1 - OVERLAP_ASLEEP_RADII) * r;
    if (is_deep && out.normal.z < 0 &&
        shape.z0 - 2 * r < terrain_height(ctx->terrain, at.x, at.y)) {
        shape = shape_lowered(shape, COLLIDER_MAX_SIZE_M);
        out = shape_gap(&shape, at);
    }
    out.gap_m -= r;
    return out;
}

static void touch_ground(const StepContext *ctx) {
    const Bodies *b = ctx->bodies;
    const BodyMeetings *m = b->meetings;
    for (int32_t i = 0; i < m->involved_count; i++) {
        BodyId id = m->involved[i];
        if (!bodies_is_grounded(b, id) || m->movers[id].inv_mass == 0) {
            continue;
        }
        Touch ground = contact_with_ground(ctx, id);
        if (-vec3_dot(velocity_of(b, id), ground.normal) <= BODIES_REST_SPEED_MPS) {
            add_touch(ctx, ground);
        }
    }
}

Touch contact_with_ground(const StepContext *ctx, BodyId id) {
    Contact ground = body_ground_contact(ctx, id);
    return (Touch){ .a = id,
                    .b = ctx->bodies->capacity,
                    .key = ctx->bodies->capacity,
                    .normal = ground.normal,
                    .friction = ground.friction,
                    .rolling_resistance = ground.rolling_resistance,
                    .is_ground = true };
}

/* nothing between two that both hold: a sleeper against her, or against the world */
static void add_touch(const StepContext *ctx, Touch touch) {
    Bodies *b = ctx->bodies;
    BodyMeetings *m = b->meetings;
    if (!gives_way(b, touch.a) && !gives_way(b, touch.b)) {
        return;
    }
    if (m->touch_count == m->touch_capacity) {
        b->dropped_meetings++;
        return;
    }
    m->touches[m->touch_count++] = touch;
    involve(b, touch.a);
    involve(b, touch.b);
}

static void involve(Bodies *b, int32_t mover) {
    BodyMeetings *m = b->meetings;
    if (mover == b->capacity || m->movers[mover].listed) {
        return;
    }
    m->movers[mover] = mover_of(b, mover);
    m->movers[mover].listed = true;
    m->involved[m->involved_count++] = mover;
}

/* a sleeper holds like the ground until something wakes it */
static bool gives_way(const Bodies *b, int32_t mover) {
    return mover != b->capacity && !(b->flags[mover] & BODY_ASLEEP);
}

Mover mover_of(const Bodies *b, BodyId id) {
    float r = b->radius_m[id], inv_mass = gives_way(b, id) ? 1 / b->mass_kg[id] : 0;
    return (Mover){ .vel = velocity_of(b, id),
                    .spin = { b->spin_x[id], b->spin_y[id], b->spin_z[id] },
                    .inv_mass = inv_mass,
                    .inv_mass_up = b->flags[id] & BODY_KINEMATIC ? 0 : inv_mass,
                    .inv_inertia = inv_mass * b->roll_factor[id] / (r * r),
                    .radius_m = r };
}

void contacts_relax(BodyMeetings *m, Touch *touches, int32_t count) {
    float change_mps = FLT_MAX;
    for (int32_t i = 0; i < MAX_RELAXATIONS && change_mps > RELAXED_MPS; i++) {
        change_mps = 0;
        for (int32_t k = 0; k < count; k++) {
            change_mps = fmaxf(change_mps, press(m, &touches[k]));
        }
    }
}

/* The friction is turned into the plane of the contact as it is now. A contact whose two have
 * changed places since, because one of them slept, starts from nothing. */
static void start_from_last_step(BodyMeetings *m, Touch *t) {
    int32_t i = m->first_load[t->a];
    while (i != NONE && m->loads[i].key != t->key) {
        i = m->loads[i].next;
    }
    if (i == NONE) {
        return;
    }
    const Load *load = &m->loads[i];
    float along_ns = vec3_dot(load->friction_ns, t->normal);
    t->press_ns = load->press_ns;
    t->roll_nms = load->roll_nms;
    t->friction_ns = vec3_sub(load->friction_ns, vec3_scale(t->normal, along_ns));
    kick(m, t, (Kick){ t->press_ns, t->friction_ns, t->roll_nms });
}

static void keep_for_next_step(BodyMeetings *m) {
    forget_loads(m);
    for (int32_t i = 0; i < m->touch_count; i++) {
        const Touch *t = &m->touches[i];
        m->loads[m->load_count] =
            (Load){ t->a, t->key, t->press_ns, t->friction_ns, t->roll_nms, m->first_load[t->a] };
        m->first_load[t->a] = m->load_count++;
    }
}

static void forget_loads(BodyMeetings *m) {
    for (int32_t i = 0; i < m->load_count; i++) {
        m->first_load[m->loads[i].a] = NONE;
    }
    m->load_count = 0;
}

static Vec3 at_most(Vec3 v, float limit) {
    float len_sq = vec3_dot(v, v);
    return len_sq > limit * limit ? vec3_scale(v, limit / sqrtf(len_sq)) : v;
}

/* What a push does to the speed; `lifts` is the upward part of the contact's direction at this
 * body. One that is carried is held up and down, and it steps over what is low: a pebble under a
 * foot, jammed against the ground, would trip it up. */
static Vec3 change_of(const Mover *mover, Vec3 push_ns, float lifts) {
    if (mover->inv_mass_up == 0 && lifts > STEPS_OVER) {
        return (Vec3){ 0, 0, 0 };
    }
    return (Vec3){ push_ns.x * mover->inv_mass, push_ns.y * mover->inv_mass,
                   push_ns.z * mover->inv_mass_up };
}

static void kick(BodyMeetings *m, const Touch *t, Kick by) {
    Mover *a = &m->movers[t->a], *b = &m->movers[t->b];
    Vec3 push_ns = vec3_add(vec3_scale(t->normal, by.press_ns), by.friction_ns);
    Vec3 lever = vec3_cross(t->normal, by.friction_ns); /* per metre of arm, against the spin */
    Vec3 turn_a = vec3_add(vec3_scale(lever, -a->radius_m), by.roll_nms);
    Vec3 turn_b = vec3_add(vec3_scale(lever, -b->radius_m), vec3_scale(by.roll_nms, -1));
    a->vel = vec3_add(a->vel, change_of(a, push_ns, t->normal.z));
    b->vel = vec3_sub(b->vel, change_of(b, push_ns, -t->normal.z));
    a->spin = vec3_add(a->spin, vec3_scale(turn_a, a->inv_inertia));
    b->spin = vec3_add(b->spin, vec3_scale(turn_b, b->inv_inertia));
}

/* Brings the contact to its normal speed, as far as pushing can, then stops the slip and the
 * rolling, as far as the push allows. Returns by how much a speed changed. */
static float press(BodyMeetings *m, Touch *t) {
    const Mover *a = &m->movers[t->a], *b = &m->movers[t->b];
    Vec3 arm_turn = vec3_add(vec3_scale(a->spin, -a->radius_m), vec3_scale(b->spin, -b->radius_m));
    Vec3 slip = vec3_add(vec3_sub(a->vel, b->vel), vec3_cross(arm_turn, t->normal));
    assert(a->inv_mass + b->inv_mass > 0);
    float inv_mass = a->inv_mass + b->inv_mass, away_mps = vec3_dot(slip, t->normal);
    slip = vec3_sub(slip, vec3_scale(t->normal, away_mps));
    float slip_give = inv_mass + a->inv_inertia * a->radius_m * a->radius_m +
                      b->inv_inertia * b->radius_m * b->radius_m;
    Touch before = *t;
    t->press_ns = fmaxf(0, t->press_ns + (t->away_mps - away_mps) / inv_mass);
    t->friction_ns = at_most(vec3_sub(t->friction_ns, vec3_scale(slip, 1 / slip_give)),
                             t->friction * t->press_ns);
    Kick change = { t->press_ns - before.press_ns,
                    vec3_sub(t->friction_ns, before.friction_ns),
                    { 0, 0, 0 } };
    kick(m, t, change);
    float turn_give = a->inv_inertia + b->inv_inertia;
    if (turn_give > 0) {
        float arm_m = b->radius_m > 0 ? fminf(a->radius_m, b->radius_m) : a->radius_m;
        float most_nms = t->rolling_resistance * arm_m * t->press_ns;
        Vec3 turning = vec3_sub(a->spin, b->spin);
        Vec3 stop_nms = vec3_sub(t->roll_nms, vec3_scale(turning, 1 / turn_give));
        float drill_nms = vec3_dot(stop_nms, t->normal);
        float most_drill_nms = DRILL_PATCH_FACTOR * t->friction * most_nms;
        Vec3 roll_nms = vec3_sub(stop_nms, vec3_scale(t->normal, drill_nms));
        t->roll_nms =
            vec3_add(at_most(roll_nms, most_nms),
                     vec3_scale(t->normal, clampf(drill_nms, -most_drill_nms, most_drill_nms)));
        kick(m, t, (Kick){ 0, { 0, 0, 0 }, vec3_sub(t->roll_nms, before.roll_nms) });
    }
    return (fabsf(change.press_ns) + vec3_len(change.friction_ns)) * inv_mass;
}

/* everything but the ground's part goes to the body's own step, which finds the ground's again */
static void hand_over(const StepContext *ctx) {
    Bodies *b = ctx->bodies;
    const BodyMeetings *m = b->meetings;
    for (int32_t i = 0; i < m->involved_count; i++) {
        if (m->movers[m->involved[i]].inv_mass > 0) {
            body_mark_met(b, m->involved[i]);
        }
    }
    for (int32_t i = 0; i < m->touch_count; i++) {
        const Touch *t = &m->touches[i];
        Vec3 kick_ns = vec3_add(vec3_scale(t->normal, t->press_ns), t->friction_ns);
        const int32_t both[] = { t->a, t->b };
        for (int32_t k = 0; k < 2 && !t->is_ground; k++) {
            const Mover *mover = &m->movers[both[k]];
            if (mover->inv_mass == 0) {
                continue;
            }
            BodyId id = both[k];
            float sign = k == 0 ? 1.0f : -1.0f;
            if (b->flags[id] & BODY_KINEMATIC) { /* its step knows no pushes */
                Vec3 change = change_of(mover, vec3_scale(kick_ns, sign), sign * t->normal.z);
                b->vel_x[id] += change.x;
                b->vel_y[id] += change.y;
                continue;
            }
            Vec3 push = vec3_scale(kick_ns, sign * mover->inv_mass / ctx->dt_s);
            Vec3 arm = vec3_scale(t->normal, -sign * mover->radius_m);
            Vec3 twist = vec3_scale(vec3_add(vec3_cross(arm, t->friction_ns), t->roll_nms), sign);
            b->push_x[id] += push.x;
            b->push_y[id] += push.y;
            b->push_z[id] += push.z;
            b->spin_x[id] += twist.x * mover->inv_inertia;
            b->spin_y[id] += twist.y * mover->inv_inertia;
            b->spin_z[id] += twist.z * mover->inv_inertia;
        }
    }
}

static void mend_overlaps(const StepContext *ctx) {
    const BodyMeetings *m = ctx->bodies->meetings;
    for (int32_t i = 0; i < m->touch_count; i++) {
        const Touch *t = &m->touches[i];
        float overlap_m = -t->gap_m - OVERLAP_KEPT_M;
        if (overlap_m <= 0) {
            continue;
        }
        const int32_t both[] = { t->a, t->b };
        float per_give =
            OVERLAP_MENDED * overlap_m / (m->movers[t->a].inv_mass + m->movers[t->b].inv_mass);
        for (int32_t k = 0; k < 2; k++) {
            Mover *mover = &m->movers[both[k]];
            float way_m = fminf(per_give * mover->inv_mass, MENDED_RADII * mover->radius_m);
            if (way_m > 0) {
                shift(ctx, both[k], vec3_scale(t->normal, k == 0 ? way_m : -way_m));
            }
            mover->squeezed |=
                mover->radius_m > 0 && overlap_m > OVERLAP_ASLEEP_RADII * mover->radius_m;
        }
    }
    make_room(ctx);
}

/* what is squeezed stays awake, and so does all that touches it, or it could not get out */
static void make_room(const StepContext *ctx) {
    const BodyMeetings *m = ctx->bodies->meetings;
    for (int32_t i = 0; i < m->touch_count; i++) {
        int32_t one = m->touches[i].a, other = m->touches[i].b;
        if (m->movers[one].squeezed || m->movers[other].squeezed) {
            keep_awake(ctx, one);
            keep_awake(ctx, other);
        }
    }
}

/* a sleeper that is woken here has no part in this step's pushes, so it sits the step out */
static void keep_awake(const StepContext *ctx, int32_t mover) {
    Bodies *b = ctx->bodies;
    if (mover == b->capacity) {
        return;
    }
    if (b->flags[mover] & BODY_ASLEEP) {
        body_wake(b, mover);
        body_mark_met(b, mover);
        b->spent_s[mover] = ctx->dt_s;
    }
    b->still_s[mover] = 0;
}

/* never into or through a collider: what is left of the way then goes along it.
 * Never under the ground either. */
static void shift(const StepContext *ctx, BodyId id, Vec3 by) {
    Bodies *b = ctx->bodies;
    for (int32_t leg = 0; leg < MENDING_LEGS; leg++) {
        ShapePath path = { { b->pos_x[id], b->pos_y[id], b->pos_z[id] }, by, b->radius_m[id] };
        ColliderHit hit = { .share = 1 };
        bool is_stopped =
            ctx->colliders && colliders_sweep(ctx->colliders, &path, b->shaft_m[id], &hit);
        Vec3 way = vec3_scale(by, is_stopped ? hit.share : 1);
        b->pos_x[id] += way.x;
        b->pos_y[id] += way.y;
        b->pos_z[id] += way.z;
        if (!is_stopped) {
            break;
        }
        by = vec3_sub(by, way);
        by = vec3_sub(by, vec3_scale(hit.normal, vec3_dot(by, hit.normal)));
    }
    float on_ground_m = terrain_height(ctx->terrain, b->pos_x[id], b->pos_y[id]) + b->radius_m[id];
    b->pos_z[id] = fmaxf(b->pos_z[id], on_ground_m);
}

void mover_store(Bodies *b, BodyId id, const Mover *mover) {
    b->vel_x[id] = mover->vel.x;
    b->vel_y[id] = mover->vel.y;
    b->vel_z[id] = mover->vel.z;
    b->spin_x[id] = mover->spin.x;
    b->spin_y[id] = mover->spin.y;
    b->spin_z[id] = mover->spin.z;
}

/* from here on the body's own step starts from spent_s and feels push */
void body_mark_met(Bodies *b, BodyId id) {
    if (b->flags[id] & BODY_MET) {
        return;
    }
    b->flags[id] |= BODY_MET;
    b->push_x[id] = b->push_y[id] = b->push_z[id] = b->spent_s[id] = 0;
    b->prev_x[id] = b->pos_x[id];
    b->prev_y[id] = b->pos_y[id];
    b->prev_z[id] = b->pos_z[id];
}
