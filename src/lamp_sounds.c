#include "lamp_sounds.h"

#include "struck.h"

#define NEAREST_M 3.0f /* nearer it gets no louder */
#define LAMP_UP_M 1.9f /* a lantern on its post, near enough for the ear */

/* A flame makes hardly a tone: the gas that burns up at once pushes the air, a soft low puff, and
 * the oil on the wick spits, single grains. A flame that is blown out is a short breath. TASTE, all
 * of it, and louder than life. */
/* clang-format off */
static const StruckSound TAKES    = { 95, 0.090f, 50, 0.055f, 0.260f, 62, {  160, 1300, 48000 } };
static const StruckSound SPITS    = {  0,      0,  0, 0.030f, 0.420f, 52, { 1800, 7500,   110 } };
static const StruckSound GOES_OUT = {  0,      0,  0, 0.022f, 0.110f, 55, {  350, 2400, 48000 } };
/* clang-format on */

static void add(LampSounds *sounds, const StruckSound *sound, const Ears *ears, Vec3 at,
                SoundStep *out);

void lamp_sounds_init(LampSounds *sounds, uint32_t seed, double now_s) {
    rng_seed(&sounds->rng, seed);
    sounds->heard_s = now_s;
}

void lamp_sounds_hear(LampSounds *sounds, const LampsHeard *lamps, const Ears *ears,
                      SoundStep *out) {
    for (int32_t i = 0; i < lamps->orders->count; i++) {
        const LampOrder *order = &lamps->orders->all[i];
        const bool is_new = order->since_s >= sounds->heard_s && order->since_s < lamps->now_s;
        if (!is_new || order->burnt_by_its_own_hour) {
            continue;
        }
        const Vec2 xy = order->at_m;
        const Vec3 at = { xy.x, xy.y, terrain_height(lamps->terrain, xy.x, xy.y) + LAMP_UP_M };
        if (order->burns) {
            add(sounds, &TAKES, ears, at, out);
            add(sounds, &SPITS, ears, at, out);
        } else {
            add(sounds, &GOES_OUT, ears, at, out);
        }
    }
    sounds->heard_s = lamps->now_s;
}

static void add(LampSounds *sounds, const StruckSound *sound, const Ears *ears, Vec3 at,
                SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, 1);
        ears_place(ears, at, strike);
        const float far_m = vec3_len(vec3_sub(at, ears->at));
        const float left = fminf(far_m / NEAREST_M, 1); /* or the last one would drown the rest */
        strike->gain = (SoundSides){ strike->gain.left * left, strike->gain.right * left };
    }
}
