#include "rope_sounds.h"

#include "hash.h"
#include "struck.h"

/* Rope on wood sticks and slips, some sixty times a second: a creak is a row of small knocks. */
#define SLIP_EVERY_S 0.016f
#define SLIPS_LEAST 7
#define SLIPS_MOST 22
#define SLIPS_FADE 0.95f
#define CREAKS_APART_S 0.32f
#define HARDEST 3.0f

/* TASTE: all levels; no recording was measured */
/* clang-format off */
static const StruckSound
    SLIP    = { 330, 0.007f, 52, 0.001f, 0.006f, 50, {  350, 1900, 48000 } },
    STRANDS = {   0, 0.010f,  0, 0.000f, 0.012f, 76, { 1400, 9000, 30000 } }, /* they tear, */
    THRUM   = {  78, 0.300f, 74, 0.002f, 0.050f, 62, {  120,  900, 48000 } }, /* the rope swings, */
    WHIPS   = {   0, 0.010f,  0, 0.060f, 0.140f, 64, {  700, 3800, 48000 } }, /* its end flies off */
    PLANK   = { 290, 0.050f, 66, 0.000f, 0.014f, 62, {  300, 3000, 48000 } };
/* clang-format on */

static SoundStrike *add(RopeSounds *sounds, const StruckSound *what, const BridgeSay *said,
                        const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, what, fminf(said->hard, HARDEST));
        ears_place(ears, said->at, strike);
    }
    return strike;
}

void rope_sounds_init(RopeSounds *sounds, const Sim *sim) {
    *sounds = (RopeSounds){ .heard = sim->bridge.said };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 9));
}

void rope_sounds_hear(RopeSounds *sounds, const RopeBridge *bridge, const Ears *ears, SoundStep *out) {
    if (bridge->said - sounds->heard > BRIDGE_SAYS) {
        sounds->heard = bridge->said - BRIDGE_SAYS;
    }
    sounds->quiet_s = fmaxf(sounds->quiet_s - SIM_DT_S, 0);
    for (; sounds->heard != bridge->said; sounds->heard++) {
        const BridgeSay *said = &bridge->says[sounds->heard % BRIDGE_SAYS];
        if (said->what == BRIDGE_TWANGS) {
            (void)add(sounds, &STRANDS, said, ears, out);
            (void)add(sounds, &THRUM, said, ears, out);
            (void)add(sounds, &WHIPS, said, ears, out);
        } else if (said->what == BRIDGE_CLATTERS) {
            (void)add(sounds, &PLANK, said, ears, out);
        } else if (said->what == BRIDGE_CREAKS && sounds->quiet_s == 0) {
            SoundStrike *creak = add(sounds, &SLIP, said, ears, out);
            if (creak) {
                creak->repeats = SLIPS_LEAST + (int32_t)(rng_unit(&sounds->rng) * (SLIPS_MOST - SLIPS_LEAST));
                creak->repeat_s = SLIP_EVERY_S * rng_range(&sounds->rng, 0.8f, 1.4f);
                creak->repeat_gain = SLIPS_FADE;
            }
            sounds->quiet_s = CREAKS_APART_S * rng_range(&sounds->rng, 0.7f, 2.0f);
        }
    }
}
