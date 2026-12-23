/* bodies_ground: a body in contact with the ground: the impulse and friction of the contact, and
 * the move along a plane, over a bend or down a crease. Only bodies_step.c includes it: it is the
 * inner part of its hot path and has to be inlined there. */
#ifndef BODIES_GROUND_H
#define BODIES_GROUND_H
#include "bodies_internal.h"

#define CREASE_MIN_BEND 1e-2f /* slopes closer than this (0.6 degrees) are one plane */

typedef struct { /* motion in the contact plane, m/s */
    Vec3 slide;  /* the centre's velocity */
    Vec3 roll;   /* the velocity the centre would have if it rolled with the present spin */
} Tangent;

typedef struct { /* one move along the ground */
    const Terrain *terrain;
    float duration_s;
} Move;

STEP_INLINE Vec3 normal_of(const TerrainSample *ground);
STEP_INLINE void stay_on_ground(const StepContext *ctx, BodyState *s, const Contact *c,
                                float duration_s);
STEP_INLINE float move_along_plane(BodyState *s, const Contact *c, const Move *move,
                                   TerrainSample *out_end);
STEP_INLINE bool slopes_differ(const TerrainSample *a, const TerrainSample *b);
STEP_INLINE bool is_held_in_crease(const BodyState *s, float climb_m, Vec3 crease);
STEP_INLINE float move_along_crease(BodyState *s, const Contact *c, const Move *move, Vec3 crease);
STEP_INLINE bool pay_for_climb(BodyState *s, float climb_m);
STEP_INLINE float kinetic_energy_j_per_kg(const BodyState *s);
STEP_INLINE Vec3 accelerated(const BodyState *s, Vec3 v, float k);

/* v plus the acceleration times k. Gravity alone has no sideways part, and the compiler may not
 * leave out adding 0 by itself. */
STEP_INLINE Vec3 accelerated(const BodyState *s, Vec3 v, float k) {
    if (s->pushed) {
        return vec3_add(v, vec3_scale(s->accel, k));
    }
    v.z -= GRAVITY_MPS2 * k;
    return v;
}

/* never reversed: zero when `by` is the whole length or more */
STEP_INLINE Vec3 shortened(Vec3 v, float by) {
    float len_sq = vec3_dot(v, v);
    return len_sq > by * by ? vec3_scale(v, 1 - by / sqrtf(len_sq)) : (Vec3){ 0, 0, 0 };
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
STEP_INLINE Tangent friction_response(Tangent before, float roll_factor, float grip_mps,
                                      float roll_drag_mps) {
    float share = 1 / (1 + roll_factor);
    Vec3 rolling = vec3_scale(vec3_add(vec3_scale(before.slide, roll_factor), before.roll), share);
    rolling = shortened(rolling, roll_factor * roll_drag_mps * share);
    Vec3 change = vec3_sub(rolling, before.slide);
    float change_sq = vec3_dot(change, change);
    if (change_sq <= grip_mps * grip_mps) {
        return (Tangent){ rolling, rolling };
    }
    Vec3 kick = vec3_scale(change, grip_mps / sqrtf(change_sq));
    Vec3 roll = vec3_sub(before.roll, vec3_scale(kick, roll_factor));
    return (Tangent){ vec3_add(before.slide, kick), shortened(roll, roll_factor * roll_drag_mps) };
}

/* the ground's impulse on a body moving into it: the normal part reverses the
 * approach by `restitution`, the tangential part is friction at the contact
 * point, limited by Coulomb's law, and it is what makes a sphere spin */
STEP_INLINE void contact_impulse(BodyState *s, const Contact *c, float restitution) {
    float normal_speed_mps = vec3_dot(s->vel, c->normal);
    if (normal_speed_mps >= 0) {
        return;
    }
    float per_m = 1 / s->radius_m;
    float normal_kick_mps = -(1 + restitution) * normal_speed_mps; /* impulse per kg */
    float spin_about_normal = vec3_dot(s->spin, c->normal);
    Tangent before = { vec3_sub(s->vel, vec3_scale(c->normal, normal_speed_mps)),
                       vec3_scale(vec3_cross(s->spin, c->normal), s->radius_m) };
    Tangent after = friction_response(before, s->roll_factor, c->friction * normal_kick_mps,
                                      c->rolling_resistance * normal_kick_mps);
    /* spin about the normal is slowed by friction over the contact patch, whose
     * radius is rolling_resistance * radius_m */
    float drill_rad_s = DRILL_PATCH_FACTOR * c->friction * c->rolling_resistance * s->roll_factor *
                        normal_kick_mps * per_m;
    float spin_kept = fabsf(spin_about_normal) > drill_rad_s
                          ? spin_about_normal - copysignf(drill_rad_s, spin_about_normal)
                          : 0;
    s->vel = vec3_add(after.slide, vec3_scale(c->normal, -restitution * normal_speed_mps));
    s->spin = vec3_add(vec3_scale(c->normal, spin_kept),
                       vec3_scale(vec3_cross(c->normal, after.roll), per_m));
}

STEP_INLINE Vec3 normal_of(const TerrainSample *ground) {
    float up = 1 / sqrtf(1 + ground->slope_x * ground->slope_x + ground->slope_y * ground->slope_y);
    return (Vec3){ -ground->slope_x * up, -ground->slope_y * up, up };
}

/* Resting, sliding or rolling for `duration_s`. Where the ground bends away
 * from the plane the body moved along, the height it gains or loses is paid
 * from, or returned to, its kinetic energy. Between two slopes that face each
 * other only the motion across the crease can pay for the way up the far one:
 * without enough of it the body is held in the crease and moves along that. */
STEP_INLINE void stay_on_ground(const StepContext *ctx, BodyState *s, const Contact *c,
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
STEP_INLINE float move_along_plane(BodyState *s, const Contact *c, const Move *move,
                                   TerrainSample *out_end) {
    float approach_mps = fmaxf(0, -vec3_dot(s->vel, c->normal));
    Vec3 from = s->pos, vel_before = vec3_add(s->vel, vec3_scale(c->normal, approach_mps));
    s->vel = accelerated(s, s->vel, move->duration_s);
    contact_impulse(s, c, 0);
    s->pos = vec3_add(from, vec3_scale(vec3_add(vel_before, s->vel), 0.5f * move->duration_s));
    *out_end = terrain_sample(move->terrain, s->pos.x, s->pos.y);
    double along_plane_m = (double)c->ground.slope_x * (double)(s->pos.x - from.x) +
                           (double)c->ground.slope_y * (double)(s->pos.y - from.y);
    s->pos.z = (float)(out_end->height_m + (double)s->radius_m);
    return (float)(out_end->height_m - c->ground.height_m - along_plane_m);
}

STEP_INLINE bool slopes_differ(const TerrainSample *a, const TerrainSample *b) {
    float dx = a->slope_x - b->slope_x, dy = a->slope_y - b->slope_y;
    return dx * dx + dy * dy > CREASE_MIN_BEND * CREASE_MIN_BEND;
}

/* `crease` is along the line the two slopes share, as long as the sine of the angle between them */
STEP_INLINE bool is_held_in_crease(const BodyState *s, float climb_m, Vec3 crease) {
    float sine_sq = vec3_dot(crease, crease), speed_sq = vec3_dot(s->vel, s->vel);
    if (speed_sq == 0) {
        return false;
    }
    float along = vec3_dot(s->vel, crease);
    float share_across = 1 - along * along / (sine_sq * speed_sq);
    return GRAVITY_MPS2 * climb_m > share_across * kinetic_energy_j_per_kg(s);
}

/* along their shared line two slopes act as one plane that has the line's own tilt */
STEP_INLINE float move_along_crease(BodyState *s, const Contact *c, const Move *move, Vec3 crease) {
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

/* false, and the body stopped, when it has less kinetic energy than the climb costs */
STEP_INLINE bool pay_for_climb(BodyState *s, float climb_m) {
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
STEP_INLINE float kinetic_energy_j_per_kg(const BodyState *s) {
    float linear = 0.5f * vec3_dot(s->vel, s->vel);
    float rim_speed_sq = vec3_dot(s->spin, s->spin) * s->radius_m * s->radius_m;
    return s->roll_factor > 0 ? linear + 0.5f * rim_speed_sq / s->roll_factor : linear;
}
#endif
