/* sound: turns what happens into the samples of two ears. It knows no simulation and no sound card:
 * sound_mix is a pure function of the state and of what was posted, so the same posts give the same
 * samples, on the card, into a file or in a test.
 *
 * Everything is made from two things:
 *   - a bed is noise that goes on (wind, grass); each post says how loud and how bright it is now,
 *     and the mixer glides there;
 *   - a strike is over by itself (a foot, later a sword on a stone): a tone that dies away, or
 *     noise, or both.
 * All levels are sound pressures at her ears in pascals.
 *
 * One thread posts and one mixes, without a lock: a post is a whole step of the simulation, put
 * into a ring. sound_mix neither allocates nor waits nor calls the system. */
#ifndef SOUND_H
#define SOUND_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "rng.h"

#define SOUND_HZ 48000
#define SOUND_CHANNELS 2      /* left, right, left, ... */
#define SOUND_VOICES 32       /* strikes heard at once; one more takes the place of the weakest */
#define SOUND_CHOIR_VOICES 16 /* the same again for what is_choir */
#define SOUND_STEP_STRIKES 16 /* in one post */
#define SOUND_QUEUE_STEPS 64u /* a power of 2 */

typedef struct {
    float left, right;
} SoundSides;

/* What is left of white noise between two gentle corners (6 dB an octave each). It comes as single
 * grains, so many a second: few crackle, many hiss. */
typedef struct {
    float low_hz, high_hz, grains_per_s;
} SoundNoise;

typedef struct {
    float delay_s; /* from now */
    float rise_s;  /* the start of both parts */
    float tone_pa; /* at its first peak, if it did not fade; 0: no tone */
    float tone_hz;
    float tone_fade_s; /* to 1/e */
    float hold_s;      /* it stays as loud as it began for so long, and only then dies away */
    float tone_to_hz;  /* the tone glides there while it is held; 0: it stays */
    float noise_pa;    /* rms, the same way; 0: no noise */
    float noise_fade_s;
    SoundNoise noise;
    SoundSides gain; /* with this and the next from ears_place in ears.h */
    float air_hz;    /* the way through the air takes what is above; 0: nothing */
    /* The same again so many times, one voice for all of them: the pulses of a cricket. repeat_s
     * is from start to start, and each is repeat_gain times as loud as the one before. */
    int32_t repeats;
    float repeat_s, repeat_gain;
    bool is_choir; /* animals and drops: they have voices of their own and never take one from a
                      step or a blow */
} SoundStrike;

typedef struct {
    SoundSides pa; /* rms at each ear */
    SoundNoise noise;
    float unrest, unrest_hz; /* the level flutters by itself: by what part of it, how fast */
    /* Over 0: only what is this near to ring_hz is let through, instead of what lies between the
     * corners of the noise: many animals that sing on one pitch. */
    float ring_width_hz, ring_hz;
} SoundBed;

typedef enum {
    SOUND_BED_WIND,
    SOUND_BED_GRASS,
    SOUND_BED_SEA,       /* the whole shore, from far */
    SOUND_BED_BREAKER_1, /* the wave that breaks near her, and the one after it */
    SOUND_BED_BREAKER_2,
    SOUND_BED_RAIN_SOFT, /* on grass, leaves and soil */
    SOUND_BED_RAIN_HARD, /* on stone, roof and water */
    SOUND_BED_CRICKETS,
    SOUND_BED_CICADAS,
    SOUND_BED_RIVER_LOW,  /* the rush */
    SOUND_BED_RIVER_HIGH, /* the foam over it */
    SOUND_BED_FALL_ROAR,
    SOUND_BED_FALL_HISS,
    SOUND_BED_KNOCKER, /* a thin stream into a bamboo tube */
    SOUND_BED_FIRE, /* in the hearth of a house */
    SOUND_BED_HULL, /* water along a boat */
    SOUND_BED_DOOR, /* that slides in its groove */
    SOUND_BEDS
} SoundBedKind;

typedef struct {    /* one step of the simulation */
    float loudness; /* 0..1: the player's volume, 0 while the game is paused */
    float hushed;   /* 0..1: so much is taken at once from all that sounds, what rings on too */
    SoundBed bed[SOUND_BEDS];
    int32_t strike_count;
    SoundStrike strikes[SOUND_STEP_STRIKES];
} SoundStep;

typedef struct { /* a SoundNoise as the samples need it */
    float grain_chance, grain_size;
    float low_share, high_share; /* of the way to its input that each filter goes in a sample */
    float ring_on, ring_back;    /* how much of its last two samples a ringing bed keeps; or 0 */
} SoundFilter;

typedef struct {     /* one ear's own noise of a bed */
    float low, high; /* or the last two samples of a bed that rings */
    float pa, wanted_pa;
    float unrest; /* mean 0, spread 1 */
} SoundBedEar;

typedef struct {
    bool active;
    SoundStrike strike;
    int32_t wait;                  /* samples until it begins */
    int32_t repeats, until_repeat; /* still to come; samples */
    int32_t held_ticks;            /* still to come */
    float tone_hz;
    float missing, rise_keeps;            /* 1 - how far it has risen */
    float tone_x, tone_y, turn_x, turn_y; /* a pointer that turns and shrinks */
    float noise_pa, noise_keeps;
    SoundFilter filter;
    float low, high, air, air_share;
    SoundSides gain;
    float heard_pa; /* its parts together, now or when it begins, in the nearer ear */
} SoundVoice;

typedef struct {
    /* the ring: `posted` is written by the thread that posts, `taken` by the one that mixes */
    SoundStep queue[SOUND_QUEUE_STEPS];
    uint32_t posted, taken;
    /* all below belongs to the one that mixes */
    Rng rng;
    float loudness, wanted_loudness;
    float hushed, wanted_hushed;
    SoundBed wanted[SOUND_BEDS];  /* of the last post */
    SoundNoise noise[SOUND_BEDS]; /* on its way there */
    SoundFilter filter[SOUND_BEDS];
    SoundBedEar ear[SOUND_BEDS][SOUND_CHANNELS];
    SoundVoice voice[SOUND_VOICES + SOUND_CHOIR_VOICES]; /* the choir last */
    int32_t until_tick;
    float cut[SOUND_CHANNELS]; /* what the voices that gave way leave behind: it dies away */
    float cut_keeps;
    uint32_t cut_voices; /* so many gave way */
} Sound;

/* dB re 20 uPa */
static inline float sound_pascals(float level_db) {
    return 20e-6f * powf(10, level_db / 20);
}

void sound_init(Sound *sound, uint32_t seed); /* silence */
/* False when nobody has mixed for SOUND_QUEUE_STEPS posts: then this one is lost. */
bool sound_post(Sound *sound, const SoundStep *step);
/* room for one more strike in the step, or NULL: then the step has enough of them */
SoundStrike *sound_step_add(SoundStep *step);
/* The next `frames` samples of both ears, each within -1 .. 1. How they are cut into calls changes
 * nothing but the moment at which a post is noticed. */
void sound_mix(Sound *sound, float *out_stereo, int32_t frames);
#endif
