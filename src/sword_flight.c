#include "sword_flight.h"

#include "hero_sword.h"
#include "physics_constants.h"
#include "rotation.h"

#define LEANS 0.30f /* it stands so much aslant, the way it came */
#define TREMBLES_RAD 0.07f
#define TREMBLES_HZ 8.5f
#define TREMBLES_FOR_S 0.28f

static KatanaPose turned_by(const SwordFlight *flight, float turn_rad) {
    const Vec3 turn = vec3_scale(flight->axis, turn_rad);
    return (KatanaPose){ flight->from.guard,
                         body_axes_from(rotation_apply(turn, flight->from.axes.left),
                                        rotation_apply(turn, flight->from.axes.up)) };
}

void sword_flight_begin(SwordFlight *flight, const KatanaPose *from, float blade_m, Vec3 sticks_at,
                        float flight_s, int32_t turns) {
    const Vec3 way = vec3_sub(sticks_at, from->guard), fwd = from->axes.fwd;
    const Vec2 along = vec2_norm((Vec2){ way.x, way.y });
    const Vec3 ends = vec3_norm((Vec3){ LEANS * along.x, LEANS * along.y, -1 });
    /* end over end: about what is square to how it points now and how it points then */
    Vec3 axis = vec3_cross(fwd, ends);
    if (vec3_len(axis) < 0.05f) {
        axis = vec3_cross(fwd, (Vec3){ along.y, -along.x, 0.1f });
    }
    *flight = (SwordFlight){ .from = *from,
                             .axis = vec3_norm(axis),
                             .flight_s = flight_s,
                             .blade_m = blade_m,
                             .balance_m = SWORD_BALANCE_M * blade_m / BLADE_M };
    const float angle = acosf(clampf(vec3_dot(fwd, ends), -1, 1));
    flight->turn_rad = angle + TAU_F * (float)turns;
    const Vec3 to = vec3_sub(sticks_at, vec3_scale(ends, blade_m - SWORD_STICKS_M));
    flight->balance = vec3_add(from->guard, vec3_scale(fwd, flight->balance_m));
    const Vec3 end = vec3_add(to, vec3_scale(ends, flight->balance_m));
    flight->vel_mps = vec3_scale(vec3_sub(end, flight->balance), 1 / flight_s);
    flight->vel_mps.z += 0.5f * GRAVITY_MPS2 * flight_s;
}

KatanaPose sword_flight_pose(const SwordFlight *flight, float age_s) {
    const float t = fminf(age_s, flight->flight_s), stood_s = age_s - t;
    KatanaPose pose = turned_by(flight, flight->turn_rad * t / flight->flight_s);
    Vec3 balance = vec3_add(flight->balance, vec3_scale(flight->vel_mps, t));
    balance.z -= 0.5f * GRAVITY_MPS2 * t * t;
    pose.guard = vec3_sub(balance, vec3_scale(pose.axes.fwd, flight->balance_m));
    if (stood_s > 0) { /* about where it goes into the ground */
        const float in_m = flight->blade_m - SWORD_STICKS_M;
        const Vec3 ground = vec3_add(pose.guard, vec3_scale(pose.axes.fwd, in_m));
        const float off =
            TREMBLES_RAD * expf(-stood_s / TREMBLES_FOR_S) * sinf(TAU_F * TREMBLES_HZ * stood_s);
        pose.axes = turned_by(flight, flight->turn_rad + off).axes;
        pose.guard = vec3_sub(ground, vec3_scale(pose.axes.fwd, in_m));
    }
    return pose;
}

float sword_flight_hits_mps(const SwordFlight *flight) {
    Vec3 mps = flight->vel_mps;
    mps.z -= GRAVITY_MPS2 * flight->flight_s;
    return vec3_len(mps);
}
