/* struck: the sound of two things that hit each other, or rub, written down as one row of a table:
 * what rings and what crumbles, at one hardness of the blow. */
#ifndef STRUCK_H
#define STRUCK_H
#include "rng.h"
#include "sound.h"

typedef struct { /* at 1 m, for a hardness of 1; levels in dB re 20 uPa, 0: none of it */
    float tone_hz, tone_fade_s, tone_db;
    float rise_s, noise_fade_s, noise_db;
    SoundNoise noise;
} StruckSound;

/* Harder is louder, shorter and brighter, and no two are quite alike. hardness: the momentum that
 * changes hands, against that of the table. For ears_place it still has to be. */
SoundStrike struck(Rng *rng, const StruckSound *sound, float hardness);
/* by up to this part more or less */
float struck_varied(Rng *rng, float by);
float struck_pascals(float level_db);
#endif
