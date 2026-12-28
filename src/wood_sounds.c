#include "wood_sounds.h"

#include <math.h>

#include "hash.h"
#include "struck.h"

#define CUT_TABLE_J 50.0f
#define BITE_TABLE_J 12.0f
#define THUD_TABLE_NS 45.0f /* half of a signboard that comes down */
#define CROWN_TABLE_NS 200.0f
#define HARDEST 3.75f       /* so hard is that for the table */
/* as loud as it is hard: struck() lifts what is soft (RANGE_POWER), and a knock that nobody can see
 * would be heard as a blow */
#define SOFTER_POWER 1.67f

/* All levels TASTE: no measurements were found. Dry wood on soil: the soil takes the blow, dull and
 * short, and the board itself knocks. */
/* clang-format off */
static const StruckSound
    CRACK = {   0, 0.010f,  0, 0.000f, 0.008f, 74, { 1500, 8000, 48000 } }, /* the fibres */
    CHOP  = { 310, 0.045f, 68, 0.001f, 0.025f, 66, {  300, 2600, 48000 } }, /* the board */
    SOIL  = {  85, 0.070f, 68, 0.003f, 0.050f, 66, {  100,  800, 48000 } },
    BOARD = { 240, 0.050f, 64, 0.001f, 0.015f, 60, {  250, 2200, 48000 } }, /* that lands */
    KNOCK = { 380, 0.060f, 64, 0.000f, 0.012f, 60, {  400, 3500, 48000 } }, /* wood on wood */
    TWIGS = {   0, 0.010f,  0, 0.020f, 0.160f, 72, {  700, 5000, 48000 } },
    RUSTLE = {  0, 0.010f,  0, 0.090f, 0.550f, 70, { 1200, 7000, 48000 } },
    FRAME = {  95, 0.090f, 74, 0.001f, 0.070f, 72, {  180, 3200, 48000 } }, /* of a lantern, breaks */
    FLARE = {   0, 0.010f,  0, 0.060f, 0.350f, 70, {   70,  700,  3000 } }; /* its oil */
/* clang-format on */

static void add(WoodSounds *sounds, const StruckSound *sound, const WoodKnock *knock,
                float hardness, const Ears *ears, SoundStep *out);

void wood_sounds_init(WoodSounds *sounds, const Sim *sim) {
    *sounds = (WoodSounds){ .heard = sim->wood.knocked };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 8));
}

void wood_sounds_hear(WoodSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const Wood *wood = &sim->wood;
    if (wood->knocked - sounds->heard > WOOD_KNOCKS) {
        sounds->heard = wood->knocked - WOOD_KNOCKS;
    }
    for (; sounds->heard != wood->knocked; sounds->heard++) {
        const WoodKnock *knock = &wood->knocks[sounds->heard % WOOD_KNOCKS];
        const float hit = HARDEST * powf(knock->hard / THUD_TABLE_NS, SOFTER_POWER);
        switch (knock->kind) {
        case WOOD_BITE: add(sounds, &CRACK, knock, knock->hard / BITE_TABLE_J, ears, out); break;
        case WOOD_CUT:
            add(sounds, &CHOP, knock, knock->hard / CUT_TABLE_J, ears, out);
            break;
        case WOOD_THUD:
            add(sounds, &SOIL, knock, hit, ears, out);
            add(sounds, &BOARD, knock, hit, ears, out);
            break;
        case WOOD_KNOCK: add(sounds, &KNOCK, knock, hit, ears, out); break;
        case WOOD_CROWN: /* its weight, twigs that snap, and the leaves over them */
            add(sounds, &SOIL, knock, hit, ears, out);
            add(sounds, &TWIGS, knock, knock->hard / CROWN_TABLE_NS, ears, out);
            add(sounds, &RUSTLE, knock, knock->hard / CROWN_TABLE_NS, ears, out);
            break;
        case WOOD_BURST:
            add(sounds, &FRAME, knock, 1, ears, out);
            add(sounds, &FLARE, knock, 1, ears, out);
            break;
        }
    }
}

static void add(WoodSounds *sounds, const StruckSound *sound, const WoodKnock *knock,
                float hardness, const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, fminf(hardness, 4));
        ears_place(ears, knock->at_m, strike);
    }
}
