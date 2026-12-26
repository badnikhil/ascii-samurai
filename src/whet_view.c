#include "whet_view.h"

/* the camera while she kneels at her whetstone; the place is against her seat */
#define WORK_FROM_M 3.6f
#define WORK_PITCH_RAD 0.34f
#define WORK_AT_M ((Vec3){ 0.42f, 0.00f, -0.50f })
#define LOOK_UP_M 0.30f /* higher while she holds the blade up */

bool whet_view_step(Scene *s) {
    const Whetstone *whet = &s->sim.whetstone;
    Orbit *orbit = &s->orbit;
    const bool is_there = s->sim.whet_pose.kneel.state >= KNEEL_DOWN;
    if (!whetstone_runs(whet) || !is_there) {
        orbit->held_pitch = s->is_at_work ? s->orbit_before.held_pitch : orbit->held_pitch;
        s->is_at_work = false;
        return false;
    }
    if (!s->is_at_work) {
        s->orbit_before = *orbit;
        orbit->held_pitch = orbit_pitch(orbit);
        s->is_at_work = true;
    }
    Orbit to = s->orbit_before;
    const bool leaves = whet->doing == WHET_RISES;
    to.held_pitch = leaves ? orbit_pitch(&to) : WORK_PITCH_RAD;
    to.wanted_m = leaves ? to.wanted_m : WORK_FROM_M;
    to.follow = leaves ? whet->at : whetstone_place(whet, WORK_AT_M);
    to.follow.z += whet->doing == WHET_LOOKS ? LOOK_UP_M : 0;
    orbit_watch(orbit, &to, leaves ? 4.0f : 2.2f, SIM_DT_S);
    return true;
}
