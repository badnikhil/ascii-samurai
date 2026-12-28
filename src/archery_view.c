#include "archery_view.h"

#define STANDS_OFF_M 13.0f
#define PITCH_RAD 0.15f
#define AHEAD_M 2.5f /* the middle of the picture, from her along the shot, */
#define ASIDE_M 1.1f /* and to the right of it: she does not hide the target */
#define GOES_PER_S 3.2f
#define GOES_BACK_S 1.6f

bool archery_view_step(Scene *s) {
    Orbit *orbit = &s->orbit;
    Vec2 way;
    const bool shoots = archery_is_watched(&s->sim.archery, &way);
    if (shoots && s->aims_s <= 0) {
        s->orbit_before = *orbit;
        orbit->held_pitch = orbit_pitch(orbit);
    }
    s->aims_s = shoots ? GOES_BACK_S : s->aims_s - SIM_DT_S;
    if (s->aims_s <= 0) {
        orbit->held_pitch = s->was_aiming ? s->orbit_before.held_pitch : orbit->held_pitch;
        s->was_aiming = false;
        return false;
    }
    s->was_aiming = true;
    const Vec3 her = s->sim.world.ents[s->marker].pos;
    Orbit to = s->orbit_before;
    to.held_pitch = shoots ? PITCH_RAD : orbit_pitch(&s->orbit_before);
    const Vec3 rides_mps = s->sim.world.ents[s->marker].vel;
    to.follow = vec3_add(her, vec3_scale(rides_mps, 2 / GOES_PER_S)); /* a glide trails so much */
    if (shoots) {
        to.yaw_rad = atan2f(way.y, way.x);
        to.wanted_m = STANDS_OFF_M;
        to.follow.x += AHEAD_M * way.x + ASIDE_M * way.y;
        to.follow.y += AHEAD_M * way.y - ASIDE_M * way.x;
    }
    orbit_watch(orbit, &to, GOES_PER_S, SIM_DT_S);
    return true;
}
