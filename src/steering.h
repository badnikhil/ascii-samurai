/* steering: how something that lives finds its way over the ground: an animal, later a villager.
 * The steer_ functions say which velocity it would like to have; walker_steer turns a body that
 * cannot go sideways towards it, no quicker than its feet hold. Pure functions of what they are
 * given; nobody's state is kept here, and nothing knows what kind of creature it moves.
 *
 * Desired velocities after Reynolds (1999), the push between neighbours after Helbing and Molnar
 * (1995). */
#ifndef STEERING_H
#define STEERING_H
#include "colliders.h"
#include "terrain.h"
#include "vec.h"

typedef struct {
    Vec2 at_m;
    float heading_rad;
    float speed_mps; /* along the heading */
    float turn_radps;
} Stepper;

typedef struct {
    float speeds_up_mps2, brakes_mps2;
    float across_mps2; /* the most its feet hold in a curve: turning rate = this / speed */
    float turn_radps;  /* and never quicker than this, also on the spot */
} WalkerLimits;

/* a step towards the wanted velocity; 0 stops it where it is. It turns before it runs: what lies
 * behind it is reached in a curve. at_m is moved along. */
void walker_steer(Stepper *walker, Vec2 wanted_mps, const WalkerLimits *limits, float dt_s);

/* to `to` at `speed_mps`, slower within slow_m of it, 0 there */
Vec2 steer_to(Vec2 at_m, Vec2 to_m, float speed_mps, float slow_m);
Vec2 steer_from(Vec2 at_m, Vec2 from_m, float speed_mps);
/* What a neighbour whose edge is gap_m away adds: strong at a touch, a third for every fall_off_m.
 * Straight away from it; for two in one place to the east. */
Vec2 steer_apart(Vec2 at_m, Vec2 other_m, float gap_m, float push_mps, float fall_off_m);

typedef struct { /* what it looks out for on its way; borrowed */
    const Terrain *terrain;
    const Colliders *colliders;
    float radius_m;
    float steepest;     /* rise over run it still climbs */
    float wades_m;      /* so deep it goes into water */
    float steps_over_m; /* what is no higher than this is not in its way */
    bool goes_on_tops;  /* it goes over bridges too, from stands_m, the height where it is now */
    float stands_m;
} WayAhead;
/* The wanted velocity turned to the nearest side on which the next ahead_m are free; as it was
 * when all are barred. */
Vec2 steer_clear(const WayAhead *way, Vec2 at_m, Vec2 wanted_mps, float ahead_m);
/* are the next ahead_m along the unit vector free? */
bool way_is_free(const WayAhead *way, Vec2 at_m, Vec2 along, float ahead_m);

static inline Vec2 walker_vel(const Stepper *w) {
    return (Vec2){ cosf(w->heading_rad) * w->speed_mps, sinf(w->heading_rad) * w->speed_mps };
}
#endif
