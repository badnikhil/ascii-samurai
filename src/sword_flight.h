/* sword_flight: a sword that is torn out of a hand. It whirls end over end through the air and
 * comes down point first where it is told to, stands in the ground there and trembles out. Its way
 * is worked out from both ends, so it begins exactly as the hand held it. */
#ifndef SWORD_FLIGHT_H
#define SWORD_FLIGHT_H
#include "thrown_katana.h"

typedef struct {
    KatanaPose from;
    Vec3 balance, vel_mps; /* of its centre of mass, as it leaves the hand */
    Vec3 axis;             /* unit: it turns about that */
    float turn_rad, flight_s;
    float blade_m, balance_m; /* the centre of mass, from the guard */
} SwordFlight;

/* sticks_at: on the ground; turns: whole ones on the way, 1 or 2 */
void sword_flight_begin(SwordFlight *flight, const KatanaPose *from, float blade_m, Vec3 sticks_at,
                        float flight_s, int32_t turns);
/* age_s after it left the hand, however long that is */
KatanaPose sword_flight_pose(const SwordFlight *flight, float age_s);
/* how fast its point goes when it meets the ground */
float sword_flight_hits_mps(const SwordFlight *flight);
#define SWORD_STICKS_M 0.14f /* so deep */
#endif
