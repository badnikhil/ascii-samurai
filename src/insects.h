/* insects: crickets by night, cicadas by day. Each cricket near her has its place in the grass and
 * its own song there; those farther off are one bed of sound, and so are the cicadas. How many
 * sing and how fast: the season, the light, the warmth, the wind and the rain. A cricket falls
 * silent when she comes near and takes some time to begin again. */
#ifndef INSECTS_H
#define INSECTS_H
#include "ears.h"
#include "sim.h"

#define CRICKET_SQUARES 8 /* per side of the map that goes with her; a power of 2 */

typedef struct {
    int32_t ix, iy; /* the square it stands for */
    float song;     /* the way to its next chirp, 0..1 */
    float hushed_s; /* still to come */
} Cricket;

typedef struct {
    Rng rng;
    Cricket crickets[CRICKET_SQUARES][CRICKET_SQUARES]; /* row and column modulo the side */
    float swell;                                        /* of the cicadas, mean 0, spread 1 */
} Insects;

void insects_init(Insects *insects, uint32_t seed);
void insects_hear(Insects *insects, const Sim *sim, const Ears *ears, SoundStep *out);
/* 0..1: the part of all crickets that sing under this sky, and of all cicadas */
float insects_crickets_out(const Sim *sim);
float insects_cicadas_out(const Sim *sim);
/* chirps a minute of a tree cricket: Dolbear's law */
float insects_chirps_per_min(float temp_c);
#endif
