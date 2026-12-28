/* bell_ring: the wave that goes out from a struck bell, for all that answers it. The sound itself
 * comes with the speed of sound (ears.h). What one sees arrive is a ring SLOWER than that, or it
 * would be over in seven pictures: taste, as is that air moves things at all. */
#ifndef BELL_RING_H
#define BELL_RING_H
#include <stdbool.h>

#include "clock.h"
#include "vec.h"

#define BELL_RING_MPS 24.0f   /* sound is 14 times as fast */
#define BELL_RING_NEAR_M 6.0f /* here it has half of its strength */
#define BELL_RING_FADES_M 28.0f
#define BELL_RING_ENDS_M 45.0f /* beyond this there is only the sound */

typedef struct {
    bool is_on;
    Vec3 at;     /* the place that was struck */
    float age_s; /* after this step; it has gone out for so long */
    float hard;  /* 1: a blow of BELL_FULL_BLOW_J */
} BellRing;

/* how hard it is so far out */
static inline float bell_ring_left(const BellRing *ring, float far_m) {
    return ring->is_on ? ring->hard * BELL_RING_NEAR_M / (BELL_RING_NEAR_M + far_m) *
                             (1 - smoothf(BELL_RING_FADES_M, BELL_RING_ENDS_M, far_m))
                       : 0;
}

/* whether something that goes out from the bell so fast gets there in this step */
static inline bool bell_wave_meets(const BellRing *ring, float far_m, float mps) {
    return ring->is_on && far_m < mps * ring->age_s && far_m >= mps * (ring->age_s - SIM_DT_S);
}

/* how hard the ring meets a place in this step; 0: it is not there now */
static inline float bell_ring_meets(const BellRing *ring, Vec2 at) {
    const float far_m = hypotf(at.x - ring->at.x, at.y - ring->at.y);
    return bell_wave_meets(ring, far_m, BELL_RING_MPS) ? bell_ring_left(ring, far_m) : 0;
}
#endif
