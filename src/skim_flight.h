/* skim_flight: one stone in the air and on the water. A flat one that comes in low, fast and
 * spinning is pushed up by the water it planes on and leaps; every touch costs it speed, till it
 * sinks. How often it leaps is nowhere written down: it follows from the forces.
 *
 * The push of the water on the wetted part S of a disc: rho / 2 * S * |v| * (v . n), at right
 * angles to its face n (Rosellini, Hersen, Clanet and Bocquet, Skipping stones, J. Fluid Mech. 543,
 * 2005; after Bocquet, The physics of stone skipping, Am. J. Phys. 71, 2003). It acts, as under any
 * planing plate, at three quarters of the wetted length from its rear end (Wagner 1932). The stone
 * is a spinning top: what would tip it over only turns it aside, the less the faster it spins. */
#ifndef SKIM_FLIGHT_H
#define SKIM_FLIGHT_H
#include <stdbool.h>

#include "vec.h"

#define SKIM_NO_WATER (-1e6f)

typedef struct {
    float radius_m, thick_m, mass_kg; /* thick_m near 2 radius_m: a round one */
} StoneShape;

typedef struct {
    StoneShape shape;
    Vec3 at, vel;
    Vec3 up;       /* unit: out of its upper face */
    Vec3 momentum; /* angular, kg m^2 / s */
    bool is_wet;   /* touches the water */
    Vec3 came_in;  /* its velocity as it began to */
    float push_ns; /* what the water has given it since then */
} SkimFlight;

typedef enum {
    SKIM_FLIES,
    SKIM_TOUCHED, /* and left the water again, in this step */
    SKIM_SANK
} SkimEvent;

/* a granite one */
StoneShape stone_shape(float radius_m, float thick_m);
/* nose up by attack_rad against its way over the ground, its left side up by roll_rad; it spins
 * counter-clockwise seen from above, as from a right hand */
SkimFlight skim_begin(const StoneShape *shape, Vec3 at, Vec3 vel);
void skim_set_attitude(SkimFlight *f, float attack_rad, float roll_rad, float spin_radps);
/* water_m: the height of the water there, or SKIM_NO_WATER. The ground is the caller's business. */
SkimEvent skim_step(SkimFlight *f, float water_m, float dt_s);
#endif
