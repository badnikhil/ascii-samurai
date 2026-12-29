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

/* Timbers that lie on each other tremble, up to 170 knocks a second: that would hum. So one is heard
 * only when it is harder than the last ones; these are forgotten to 1/e in so many seconds. TASTE. */
#define RATTLES_S 0.8f

/* All levels TASTE: no measurements were found. Dry wood on soil: the soil takes the blow, dull and
 * short, and the board itself knocks. */
/* clang-format off */
static const StruckSound
    CRACK = {   0, 0.010f,  0, 0.000f, 0.008f, 74, { 1500, 8000, 48000 } }, /* the fibres */
    CHOP  = { 310, 0.045f, 68, 0.001f, 0.025f, 66, {  300, 2600, 48000 } }, /* the board */
    SOIL  = {  85, 0.070f, 73, 0.003f, 0.050f, 71, {  100,  800, 48000 } },
    BOARD = { 240, 0.050f, 69, 0.001f, 0.015f, 65, {  250, 2200, 48000 } }, /* that lands */
    KNOCK = { 380, 0.060f, 69, 0.000f, 0.012f, 65, {  400, 3500, 48000 } }, /* wood on wood */
    GRANITE = { 172, 0.060f, 74, 0.000f, 0.022f, 70, { 220, 3000, 48000 } }, /* a heavy block */
    RIP   = {   0, 0.010f,  0, 0.012f, 0.110f, 72, { 1800, 9500, 48000 } }, /* paper that a blade opens */
    TWIGS = {   0, 0.010f,  0, 0.020f, 0.160f, 81, {  700, 5000, 48000 } },
    RUSTLE = {  0, 0.010f,  0, 0.090f, 0.550f, 79, { 1200, 7000, 48000 } },
    FRAME = {  95, 0.090f, 74, 0.001f, 0.070f, 72, {  180, 3200, 48000 } }, /* of a lantern, breaks */
    WATER = {  210, 0.090f, 56, 0.004f, 0.160f, 70, {  350, 5200, 16000 } }, /* closes over it */
    SPRAY = {    0, 0.010f,  0, 0.060f, 0.420f, 66, { 1500, 7500, 48000 } }, /* and falls back */
    HISS  = {    0, 0.010f,  0, 0.050f, 0.900f, 73, { 2600, 9000, 48000 } }, /* of a flame in it */
    FLARE = {   0, 0.010f,  0, 0.060f, 0.350f, 70, {   70,  700,  3000 } }; /* its oil */
/* clang-format on */

static void hear_water(WoodSounds *sounds, const HeroSwim *swim, const Ears *ears, SoundStep *out);
static void add(WoodSounds *sounds, const StruckSound *sound, const WoodKnock *knock,
                float hardness, const Ears *ears, SoundStep *out);

void wood_sounds_init(WoodSounds *sounds, const Sim *sim) {
    *sounds = (WoodSounds){ .heard = sim->wood.knocked, .splashed = sim->swim.marked };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 8));
}

void wood_sounds_hear(WoodSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const Wood *wood = &sim->wood;
    if (wood->knocked - sounds->heard > WOOD_KNOCKS) {
        sounds->heard = wood->knocked - WOOD_KNOCKS;
    }
    hear_water(sounds, &sim->swim, ears, out);
    sounds->rattles_ns *= 1 - SIM_DT_S / RATTLES_S;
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
        case WOOD_PAPER: /* a rip, and the bars that snap */
            add(sounds, &RIP, knock, 1, ears, out);
            add(sounds, &CRACK, knock, knock->hard / BITE_TABLE_J, ears, out);
            break;
        case WOOD_KNOCK:
            if (knock->hard > sounds->rattles_ns) {
                sounds->rattles_ns = knock->hard;
                add(sounds, &KNOCK, knock, hit, ears, out);
            }
            break;
        case WOOD_STONE:
            add(sounds, &GRANITE, knock, hit, ears, out);
            add(sounds, &SOIL, knock, hit, ears, out);
            break;
        case WOOD_CROWN: /* its weight, twigs that snap, and the leaves over them */
            add(sounds, &SOIL, knock, hit, ears, out);
            add(sounds, &TWIGS, knock, knock->hard / CROWN_TABLE_NS, ears, out);
            add(sounds, &RUSTLE, knock, knock->hard / CROWN_TABLE_NS, ears, out);
            break;
        case WOOD_SPLASH:
        case WOOD_HISS: break; /* hear_water */
        case WOOD_BURST:
            add(sounds, &FRAME, knock, 1, ears, out);
            add(sounds, &FLARE, knock, 1, ears, out);
            break;
        }
    }
}

/* whatever fell in, not only wood */
static void hear_water(WoodSounds *sounds, const HeroSwim *swim, const Ears *ears, SoundStep *out) {
    if (swim->marked - sounds->splashed > SWIM_MARKS) {
        sounds->splashed = swim->marked - SWIM_MARKS;
    }
    for (; sounds->splashed < swim->marked; sounds->splashed++) {
        const SwimMark *mark = &swim->marks[sounds->splashed % SWIM_MARKS];
        const WoodKnock there = { .at_m = mark->at };
        if (mark->kind == SWIM_THING) {
            add(sounds, &WATER, &there, mark->hard, ears, out);
            add(sounds, &SPRAY, &there, mark->hard, ears, out);
        } else if (mark->kind == SWIM_HISS) {
            add(sounds, &HISS, &there, 1, ears, out);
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
