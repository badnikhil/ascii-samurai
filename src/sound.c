#include "sound.h"

#include <math.h>
#include <string.h>

#include "vec.h"

#define DT_S (1.0f / SOUND_HZ)
/* The pressure of a full sample at full volume, 77 dB. TASTE: it sets how loud the whole game is on
 * a speaker. What comes near it is bent, and that before the volume: no peak is above the volume.
 */
#define FULL_SCALE_PA 0.15f
/* beds and filters are worked out anew so often; in between the levels glide */
#define TICK_SAMPLES 64
#define TICK_S (TICK_SAMPLES * DT_S)
#define BED_GLIDE_S 0.04f /* two steps of the simulation: no step is heard */
#define FADE_S 0.12f      /* of the whole, for pause, focus and volume */
#define HUSH_FADE_S 0.02f
#define SILENT_PA 2e-6f     /* a tenth of the faintest sound that anybody hears */
#define VOICE_ENDS_PA 1e-4f /* 14 dB, 16 dB under the still air that is always heard */
#define CUT_FADE_S 0.003f   /* a voice that gives way does not click */
#define LOUDNESS_ENDS 1e-6f
#define LIMIT_FROM 0.5f         /* of a full sample: up to here nothing is bent */
#define UNIFORM_RMS 0.57735027f /* of a uniform number between -1 and 1 */

static void take_posts(Sound *sound);
static void glide_all(Sound *sound);
static void start_strike(Sound *sound, const SoundStrike *strike);
static SoundVoice *free_voice(Sound *sound, int32_t first, int32_t count);
static void begin_sounding(SoundVoice *voice, float level);
static void turn_voice(SoundVoice *voice);
static void glide_voice(SoundVoice *voice);
static void glide_bed(Sound *sound, int32_t kind);
static void flutter(Sound *sound, int32_t kind);
static void mix_beds(Sound *sound, float ears[SOUND_CHANNELS]);
static void mix_voices(Sound *sound, float ears[SOUND_CHANNELS]);
static float next_of_voice(SoundVoice *voice, Rng *rng);
static SoundFilter filter_of(SoundNoise noise);
static SoundFilter ringing_filter_of(const SoundBed *bed);
static float filtered_grain(const SoundFilter *filter, Rng *rng, float *low, float *high);
static float ringing_grain(const SoundFilter *filter, Rng *rng, float *last, float *before);
static float next_grain(const SoundFilter *filter, Rng *rng);
static float share_per_sample(float corner_hz);
static float kept_per_sample(float fade_s);
static float limited(float sample);

void sound_init(Sound *sound, uint32_t seed) {
    memset(sound, 0, sizeof *sound);
    rng_seed(&sound->rng, seed);
    sound->cut_keeps = kept_per_sample(CUT_FADE_S);
}

bool sound_post(Sound *sound, const SoundStep *step) {
    const uint32_t posted = sound->posted;
    if (posted - __atomic_load_n(&sound->taken, __ATOMIC_ACQUIRE) == SOUND_QUEUE_STEPS) {
        return false;
    }
    sound->queue[posted % SOUND_QUEUE_STEPS] = *step;
    __atomic_store_n(&sound->posted, posted + 1, __ATOMIC_RELEASE);
    return true;
}

SoundStrike *sound_step_add(SoundStep *step) {
    return step->strike_count < SOUND_STEP_STRIKES ? &step->strikes[step->strike_count++] : NULL;
}

void sound_mix(Sound *sound, float *out_stereo, int32_t frames) {
    take_posts(sound);
    const float fades = 1 - kept_per_sample(FADE_S), hushes = 1 - kept_per_sample(HUSH_FADE_S);
    for (int32_t i = 0; i < frames; i++) {
        if (sound->until_tick == 0) {
            glide_all(sound);
            sound->until_tick = TICK_SAMPLES;
        }
        sound->until_tick--;
        float ears[SOUND_CHANNELS] = { 0 };
        mix_beds(sound, ears);
        mix_voices(sound, ears);
        sound->loudness += (sound->wanted_loudness - sound->loudness) * fades;
        sound->hushed += (sound->wanted_hushed - sound->hushed) * hushes;
        const float scale = (1 - sound->hushed) / FULL_SCALE_PA;
        if (sound->wanted_loudness == 0 && sound->loudness < LOUDNESS_ENDS) {
            sound->loudness = 0;
        }
        for (int32_t ear = 0; ear < SOUND_CHANNELS; ear++) {
            *out_stereo++ = limited(ears[ear] * scale) * sound->loudness;
        }
    }
}

static void glide_all(Sound *sound) {
    for (int32_t kind = 0; kind < SOUND_BEDS; kind++) {
        glide_bed(sound, kind);
        flutter(sound, kind);
    }
    for (int32_t i = 0; i < SOUND_VOICES + SOUND_CHOIR_VOICES; i++) {
        glide_voice(&sound->voice[i]);
    }
}

static void take_posts(Sound *sound) {
    const uint32_t posted = __atomic_load_n(&sound->posted, __ATOMIC_ACQUIRE);
    while (sound->taken != posted) {
        const SoundStep *step = &sound->queue[sound->taken % SOUND_QUEUE_STEPS];
        sound->wanted_loudness = step->loudness;
        sound->wanted_hushed = step->hushed;
        memcpy(sound->wanted, step->bed, sizeof sound->wanted);
        for (int32_t i = 0; i < step->strike_count; i++) {
            start_strike(sound, &step->strikes[i]);
        }
        __atomic_store_n(&sound->taken, sound->taken + 1, __ATOMIC_RELEASE);
    }
}

static void start_strike(Sound *sound, const SoundStrike *strike) {
    SoundVoice *voice = strike->is_choir ? free_voice(sound, SOUND_VOICES, SOUND_CHOIR_VOICES)
                                         : free_voice(sound, 0, SOUND_VOICES);
    *voice = (SoundVoice){ .active = true,
                           .strike = *strike,
                           .wait = (int32_t)(strike->delay_s * SOUND_HZ),
                           .repeats = strike->repeats,
                           .rise_keeps = kept_per_sample(strike->rise_s),
                           .filter = filter_of(strike->noise),
                           .air_share = strike->air_hz > 0 ? share_per_sample(strike->air_hz) : 1,
                           .gain = strike->gain,
                           .heard_pa = (fabsf(strike->tone_pa) + strike->noise_pa) *
                                       fmaxf(strike->gain.left, strike->gain.right) };
    begin_sounding(voice, 1);
}

/* One that is over, else the weakest, even for a new one that is weaker still. One that is on its
 * way to her ears counts as loud as it will be, and can lose its place before it is heard. */
static SoundVoice *free_voice(Sound *sound, int32_t first, int32_t count) {
    SoundVoice *weakest = &sound->voice[first];
    for (int32_t i = first; i < first + count; i++) {
        SoundVoice *voice = &sound->voice[i];
        if (!voice->active) {
            return voice;
        }
        weakest = voice->heard_pa < weakest->heard_pa ? voice : weakest;
    }
    sound->cut[0] += weakest->air * weakest->gain.left;
    sound->cut[1] += weakest->air * weakest->gain.right;
    sound->cut_voices++;
    return weakest;
}

/* the first time, and again with each repeat */
static void begin_sounding(SoundVoice *voice, float level) {
    const SoundStrike *strike = &voice->strike;
    voice->missing = 1;
    voice->tone_x = strike->tone_pa * level;
    voice->tone_y = 0;
    voice->tone_hz = strike->tone_hz;
    voice->noise_pa = strike->noise_pa * level;
    voice->held_ticks = (int32_t)ceilf(strike->hold_s / TICK_S);
    voice->until_repeat = (int32_t)(strike->repeat_s * SOUND_HZ);
    turn_voice(voice);
}

static void turn_voice(SoundVoice *voice) {
    const bool is_held = voice->held_ticks > 0;
    const float turn = TAU_F * voice->tone_hz * DT_S;
    const float keeps = is_held ? 1 : kept_per_sample(voice->strike.tone_fade_s);
    voice->turn_x = cosf(turn) * keeps;
    voice->turn_y = sinf(turn) * keeps;
    voice->noise_keeps = is_held ? 1 : kept_per_sample(voice->strike.noise_fade_s);
}

static void glide_voice(SoundVoice *voice) {
    if (!voice->active || voice->wait > 0 || voice->held_ticks == 0) {
        return;
    }
    if (voice->strike.tone_to_hz > 0) {
        voice->tone_hz += (voice->strike.tone_to_hz - voice->tone_hz) / (float)voice->held_ticks;
    }
    voice->held_ticks--;
    turn_voice(voice);
}

/* A bed that was silent takes its colour at once: there is nothing to glide from. */
static void glide_bed(Sound *sound, int32_t kind) {
    SoundNoise *noise = &sound->noise[kind];
    const SoundNoise to = sound->wanted[kind].noise;
    const float share = noise->high_hz > 0 ? TICK_S / BED_GLIDE_S : 1;
    noise->low_hz = lerpf(noise->low_hz, to.low_hz, share);
    noise->high_hz = lerpf(noise->high_hz, to.high_hz, share);
    noise->grains_per_s = lerpf(noise->grains_per_s, to.grains_per_s, share);
    const SoundBed *bed = &sound->wanted[kind];
    sound->filter[kind] = bed->ring_width_hz > 0 ? ringing_filter_of(bed) : filter_of(*noise);
}

/* Each ear by itself: a random walk that is pulled back to 0 (Ornstein and Uhlenbeck). */
static void flutter(Sound *sound, int32_t kind) {
    const SoundBed *bed = &sound->wanted[kind];
    const float pa[SOUND_CHANNELS] = { bed->pa.left, bed->pa.right };
    const float keeps = expf(-TAU_F * bed->unrest_hz * TICK_S);
    for (int32_t ear = 0; ear < SOUND_CHANNELS; ear++) {
        SoundBedEar *at = &sound->ear[kind][ear];
        const float kick = rng_range(&sound->rng, -1, 1) / UNIFORM_RMS;
        at->unrest = keeps * at->unrest + sqrtf(1 - keeps * keeps) * kick;
        at->wanted_pa = pa[ear] * fmaxf(1 + bed->unrest * at->unrest, 0);
    }
}

static void mix_beds(Sound *sound, float ears[SOUND_CHANNELS]) {
    for (int32_t kind = 0; kind < SOUND_BEDS; kind++) {
        for (int32_t ear = 0; ear < SOUND_CHANNELS; ear++) {
            SoundBedEar *at = &sound->ear[kind][ear];
            at->pa += (at->wanted_pa - at->pa) * (DT_S / BED_GLIDE_S);
            if (at->pa > SILENT_PA) {
                const SoundFilter *filter = &sound->filter[kind];
                ears[ear] +=
                    at->pa * (filter->ring_back > 0
                                  ? ringing_grain(filter, &sound->rng, &at->low, &at->high)
                                  : filtered_grain(filter, &sound->rng, &at->low, &at->high));
            }
        }
    }
}

static void mix_voices(Sound *sound, float ears[SOUND_CHANNELS]) {
    for (int32_t ear = 0; ear < SOUND_CHANNELS; ear++) {
        ears[ear] += sound->cut[ear];
        sound->cut[ear] *= sound->cut_keeps;
    }
    for (int32_t i = 0; i < SOUND_VOICES + SOUND_CHOIR_VOICES; i++) {
        SoundVoice *voice = &sound->voice[i];
        if (!voice->active) {
            continue;
        }
        if (voice->wait > 0) {
            voice->wait--;
            continue;
        }
        const float sample = next_of_voice(voice, &sound->rng);
        ears[0] += sample * voice->gain.left;
        ears[1] += sample * voice->gain.right;
    }
}

static float next_of_voice(SoundVoice *voice, Rng *rng) {
    if (voice->repeats > 0 && voice->until_repeat-- == 0) {
        const int32_t done = voice->strike.repeats - --voice->repeats;
        begin_sounding(voice, powf(voice->strike.repeat_gain, (float)done));
    }
    voice->missing *= voice->rise_keeps;
    const float x = voice->tone_x, y = voice->tone_y;
    voice->tone_x = x * voice->turn_x - y * voice->turn_y;
    voice->tone_y = x * voice->turn_y + y * voice->turn_x;
    voice->noise_pa *= voice->noise_keeps;
    const float noise =
        voice->noise_pa > 0 ? filtered_grain(&voice->filter, rng, &voice->low, &voice->high) : 0;
    const float sample = (1 - voice->missing) * (y + voice->noise_pa * noise);
    voice->air += (sample - voice->air) * voice->air_share;
    voice->heard_pa =
        (fabsf(x) + fabsf(y) + voice->noise_pa) * fmaxf(voice->gain.left, voice->gain.right);
    voice->active = voice->repeats > 0 || voice->heard_pa > VOICE_ENDS_PA;
    return voice->air;
}

/* The size makes the rms of what comes out 1. White noise of rms 1 has 2 / SOUND_HZ of its power in
 * each Hz, and the two corners let pi/2 high^2 / (low + high) Hz of it through. */
static SoundFilter filter_of(SoundNoise noise) {
    const float chance = clampf(noise.grains_per_s * DT_S, 1e-6f, 1);
    const float passes_hz =
        PI_F / 2 * noise.high_hz * noise.high_hz / fmaxf(noise.low_hz + noise.high_hz, 1);
    const float passes = fmaxf(passes_hz * 2 / SOUND_HZ, 1e-9f);
    return (SoundFilter){ .grain_chance = chance,
                          .grain_size = 1 / (UNIFORM_RMS * sqrtf(chance * passes)),
                          .low_share = share_per_sample(noise.low_hz),
                          .high_share = share_per_sample(noise.high_hz) };
}

/* Two poles at the pitch, as far inside the unit circle as the band is wide. White noise of rms 1
 * comes out with the variance (1 + b) / ((1 - b) ((1 + b)^2 - a^2)), a and b what is kept of the
 * last sample and of the one before it: the size makes that 1. */
static SoundFilter ringing_filter_of(const SoundBed *bed) {
    const float chance = clampf(bed->noise.grains_per_s * DT_S, 1e-6f, 1);
    const float radius = expf(-PI_F * bed->ring_width_hz * DT_S);
    const float on = 2 * radius * cosf(TAU_F * bed->ring_hz * DT_S), back = radius * radius;
    const float variance = (1 + back) / ((1 - back) * ((1 + back) * (1 + back) - on * on));
    return (SoundFilter){ .grain_chance = chance,
                          .grain_size = 1 / (UNIFORM_RMS * sqrtf(chance * variance)),
                          .ring_on = on,
                          .ring_back = back };
}

static float filtered_grain(const SoundFilter *filter, Rng *rng, float *low, float *high) {
    const float grain = next_grain(filter, rng);
    *low += (grain - *low) * filter->low_share;
    *high += (grain - *low - *high) * filter->high_share;
    return *high;
}

static float ringing_grain(const SoundFilter *filter, Rng *rng, float *last, float *before) {
    const float now =
        next_grain(filter, rng) + filter->ring_on * *last - filter->ring_back * *before;
    *before = *last;
    *last = now;
    return now;
}

static float next_grain(const SoundFilter *filter, Rng *rng) {
    if (filter->grain_chance < 1 && rng_unit(rng) >= filter->grain_chance) {
        return 0;
    }
    return rng_range(rng, -filter->grain_size, filter->grain_size);
}

static float share_per_sample(float corner_hz) {
    return 1 - expf(-TAU_F * corner_hz * DT_S);
}

static float kept_per_sample(float fade_s) {
    return expf(-DT_S / fmaxf(fade_s, DT_S));
}

/* bends over smoothly from LIMIT_FROM on and never reaches 1 */
static float limited(float sample) {
    const float size = fabsf(sample);
    if (size <= LIMIT_FROM) {
        return sample;
    }
    const float room = 1 - LIMIT_FROM, over = size - LIMIT_FROM;
    return copysignf(LIMIT_FROM + room * over / (room + over), sample);
}
