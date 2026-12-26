#include "skim_flight.h"

#include <math.h>

#include "physics_constants.h"
#include "rotation.h"

#define GRANITE_KGM3 2700.0f
#define PRESSED_AT 0.75f    /* of the wetted length, from the rear */
#define PILES_UP (PI_F / 2) /* the water rises before a plate that comes down on it (Wagner) */
/* By the whole lever a stone thrown by hand, some 12 turns a second, would lie on its side after
 * the second touch, and real ones do not. No measured value was found: fitted, so that a good throw
 * leaps 6 to 9 times and stays in its line. The slowest speed that still leaps does not depend on it. */
#define LEVER 0.1f
#define NEAR_WATER_PARTS 128 /* of a step at 60 Hz: a touch lasts some 10 ms */
#define LEVEL 1e-3f
#define GRAZED_NS 0.02f /* less than that is no touch: a wave of a millimetre */

typedef struct {
    float area_m2;
    float behind_m; /* where the push acts, from its middle towards its lowest edge */
} Wetted;

static Wetted wetted_part(const StoneShape *shape, float low_m, float steep);
static void feel_push(SkimFlight *f, float water_m, float dt_s);
static float flatness(const StoneShape *shape);
static float sunk_m(const SkimFlight *f);

StoneShape stone_shape(float radius_m, float thick_m) {
    /* an oval: two thirds of the box round it, as a ball is */
    const float volume = 2.0f / 3 * PI_F * radius_m * radius_m * thick_m;
    return (StoneShape){ radius_m, thick_m, GRANITE_KGM3 * volume };
}

SkimFlight skim_begin(const StoneShape *shape, Vec3 at, Vec3 vel) {
    return (SkimFlight){ .shape = *shape, .at = at, .vel = vel, .up = { 0, 0, 1 } };
}

void skim_set_attitude(SkimFlight *f, float attack_rad, float roll_rad, float spin_radps) {
    const float heading = atan2f(f->vel.y, f->vel.x);
    const Vec3 fwd = { cosf(heading), sinf(heading), 0 }, left = { -fwd.y, fwd.x, 0 };
    const Vec3 back = vec3_scale(fwd, -tanf(attack_rad)), aside = vec3_scale(left, -tanf(roll_rad));
    f->up = vec3_norm(vec3_add((Vec3){ 0, 0, 1 }, vec3_add(back, aside)));
    const float inertia = 0.5f * f->shape.mass_kg * f->shape.radius_m * f->shape.radius_m;
    f->momentum = vec3_scale(f->up, inertia * spin_radps);
}

SkimEvent skim_step(SkimFlight *f, float water_m, float dt_s) {
    const float reach_m = f->shape.radius_m + (vec3_len(f->vel) + GRAVITY_MPS2 * dt_s) * dt_s;
    const int32_t parts = f->at.z - water_m < reach_m ? NEAR_WATER_PARTS : 1;
    const float part_s = dt_s / (float)parts;
    /* the axis goes round the momentum: a top without friction, exact for any step */
    const float across = 0.25f * f->shape.mass_kg * f->shape.radius_m * f->shape.radius_m;
    SkimEvent event = SKIM_FLIES;
    for (int32_t i = 0; i < parts; i++) {
        f->vel.z -= 0.5f * GRAVITY_MPS2 * part_s;
        f->at = vec3_add(f->at, vec3_scale(f->vel, part_s));
        f->vel.z -= 0.5f * GRAVITY_MPS2 * part_s;
        f->up = vec3_norm(rotation_apply(vec3_scale(f->momentum, part_s / across), f->up));
        const bool was_wet = f->is_wet;
        feel_push(f, water_m, part_s);
        if (f->vel.z < 0 && f->at.z < water_m - sunk_m(f)) {
            return SKIM_SANK;
        }
        if (was_wet && !f->is_wet && f->push_ns > GRAZED_NS) {
            event = SKIM_TOUCHED;
        }
    }
    return event;
}

/* its middle so deep: the water closes over its upper edge */
static float sunk_m(const SkimFlight *f) {
    const float steep = sqrtf(fmaxf(1 - f->up.z * f->up.z, 0));
    return 0.5f * f->shape.thick_m + steep * f->shape.radius_m;
}

/* 1 a leaf .. 0 a ball: only as much of its face as is flat makes the water carry it */
static float flatness(const StoneShape *shape) {
    return clampf(1 - shape->thick_m / (2 * shape->radius_m), 0, 1);
}

static void feel_push(SkimFlight *f, float water_m, float dt_s) {
    const float radius_m = f->shape.radius_m;
    const float steep = fmaxf(sqrtf(fmaxf(1 - f->up.z * f->up.z, 0)), LEVEL);
    const float low_m = water_m - (f->at.z - radius_m * steep);
    const bool was_wet = f->is_wet;
    f->is_wet = low_m > 0;
    if (!f->is_wet) {
        return;
    }
    if (!was_wet) {
        f->came_in = f->vel;
        f->push_ns = 0;
    }
    const Wetted wet = wetted_part(&f->shape, low_m, steep);
    const float speed = vec3_len(f->vel), flat = flatness(&f->shape);
    const float half_rho_s = 0.5f * WATER_DENSITY_KGM3 * wet.area_m2;
    const Vec3 face = vec3_scale(f->up, -half_rho_s * flat * speed * vec3_dot(f->vel, f->up));
    /* what is not flat of it is a ball, which the water only holds back; of a thin stone it is its
     * rim, mostly behind the edge where the water leaves it, until it lies in the water whole */
    const float wetted = wet.area_m2 / (PI_F * radius_m * radius_m);
    const float rim = (1 - flat) * fmaxf(1 - flat, 2 * wetted * wetted);
    const Vec3 drag = vec3_scale(f->vel, -half_rho_s * rim * speed * 0.47f);
    const Vec3 push_ns = vec3_scale(vec3_add(face, drag), dt_s);
    f->vel = vec3_add(f->vel, vec3_scale(push_ns, 1 / f->shape.mass_kg));
    f->push_ns += vec3_len(push_ns);
    /* towards its lowest edge, in its face */
    const Vec3 down = vec3_norm(vec3_sub(vec3_scale(f->up, f->up.z), (Vec3){ 0, 0, 1 }));
    f->momentum =
        vec3_add(f->momentum, vec3_cross(vec3_scale(down, wet.behind_m), vec3_scale(face, dt_s)));
}

/* a disc that dips its lowest edge low_m deep; steep: the sine of how far it is tilted */
static Wetted wetted_part(const StoneShape *shape, float low_m, float steep) {
    const float a = shape->radius_m, chord_m = fminf(PILES_UP * low_m / steep, 2 * a);
    const float to_middle = a - chord_m;
    const float half_m = sqrtf(fmaxf(chord_m * (2 * a - chord_m), 0));
    const float area = a * a * acosf(clampf(to_middle / a, -1, 1)) - to_middle * half_m;
    return (Wetted){ area, LEVER * (a - PRESSED_AT * chord_m) };
}
