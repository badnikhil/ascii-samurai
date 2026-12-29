#include "jar_sounds.h"

#include <math.h>

#include "hash.h"
#include "struck.h"
#include "village_jars.h"

#define TABLE_J 25.0f
#define TABLE_NS 1.2f     /* the shards of a jar that land in one step */
#define LANDS_LEAST_NS 0.05f
#define TABLE_L 70.0f
#define JET_EVERY_STEPS 5 /* a trickle is many small falls */

/* All levels TASTE. Earthenware cracks dull and short. An empty jar is a bell for a moment, a full
 * one is not: what is in it holds the wall. Shards click high against each other and the ground. */
/* clang-format off */
static const StruckSound
    CRACK  = {  430, 0.030f, 70, 0.000f, 0.016f, 74, {  500,  6500, 48000 } },
    BELL   = {  610, 0.210f, 70, 0.001f, 0.012f, 60, {  800,  5000, 48000 } }, /* empty */
    HUM    = {  205, 0.055f, 67, 0.001f, 0.020f, 61, {  200,  2500, 48000 } }, /* full */
    GRIT   = { 2350, 0.022f, 62, 0.001f, 0.030f, 66, { 2200,  9000, 48000 } },
    GUSH   = {  240, 0.080f, 56, 0.030f, 0.420f, 70, {  300,  4200, 20000 } },
    SPRAY  = {    0, 0.010f,  0, 0.090f, 0.700f, 68, { 1300,  7000, 48000 } },
    RICE   = {    0, 0.010f,  0, 0.050f, 0.450f, 70, { 2800,  9500, 48000 } },
    TRICKLE = { 880, 0.035f, 50, 0.004f, 0.060f, 56, {  900,  6500, 30000 } };
/* clang-format on */

void jar_sounds_init(JarSounds *sounds, const Sim *sim) {
    *sounds = (JarSounds){ .heard = sim->jars.knocked };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 10));
}

static void add(JarSounds *sounds, const StruckSound *sound, Vec3 at, float hardness,
                const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, clampf(hardness, 0.02f, 4));
        ears_place(ears, at, strike);
    }
}

static void hear_knock(JarSounds *sounds, const JarKnock *knock, const Ears *ears,
                       SoundStep *out) {
    const float hard = knock->hard / TABLE_J;
    const bool is_dry = knock->fill == JAR_DRY;
    switch (knock->kind) {
    case JAR_BREAKS:
        add(sounds, &CRACK, knock->at, hard, ears, out);
        add(sounds, is_dry ? &BELL : &HUM, knock->at, hard, ears, out);
        if (knock->fill == JAR_RICE) {
            add(sounds, &RICE, knock->at, 1, ears, out);
        } else if (!is_dry) {
            add(sounds, &GUSH, knock->at, knock->litres / TABLE_L, ears, out);
            add(sounds, &SPRAY, knock->at, knock->litres / TABLE_L, ears, out);
        }
        break;
    case JAR_KNOCKED: add(sounds, is_dry ? &BELL : &HUM, knock->at, hard, ears, out); break;
    case JAR_PIERCED:
        add(sounds, &CRACK, knock->at, 0.6f * hard, ears, out);
        add(sounds, &HUM, knock->at, hard, ears, out);
        break;
    }
}

void jar_sounds_hear(JarSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const Jars *jars = &sim->jars;
    if (jars->knocked - sounds->heard > JAR_KNOCKS) {
        sounds->heard = jars->knocked - JAR_KNOCKS;
    }
    for (; sounds->heard != jars->knocked; sounds->heard++) {
        hear_knock(sounds, &jars->knocks[sounds->heard % JAR_KNOCKS], ears, out);
    }
    const ShardsLanding *lands = &jars->shards.lands;
    if (lands->hardest_ns > LANDS_LEAST_NS) {
        add(sounds, &GRIT, lands->at_m, lands->all_ns / TABLE_NS, ears, out);
    }
    for (int32_t i = 0; i < jars->count && sim->clock.step % JET_EVERY_STEPS == 0; i++) {
        const Jar *jar = &jars->all[i];
        for (int32_t k = 0; k < jar->hole_count && !jar->is_broken; k++) {
            const float mps =
                jar_jet_mps(sim->village.props[jar->prop].what, jar, &jar->holes[k]);
            if (mps > 0) {
                const Vec3 at = { jar->holes[k].at.x + 0.5f * jar->holes[k].out.x,
                                  jar->holes[k].at.y + 0.5f * jar->holes[k].out.y,
                                  jar->holes[k].at.z - jar->holes[k].up_m };
                add(sounds, &TRICKLE, at, 0.4f * mps, ears, out);
            }
        }
    }
}
