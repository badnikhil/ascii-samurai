#include "arrow_sounds.h"

#include <math.h>

#include "hash.h"
#include "struck.h"

#define TABLE_J 40.0f /* a shot at full draw */
#define SOFTEST 0.05f

/* All levels TASTE. The string slaps the bow and hums on; the longer a yumi, the lower its note.
 * Wood takes an arrow with a short hard knock and its shaft rings, straw and soil hardly ring. */
/* clang-format off */
static const StruckSound
    HUM    = {  146, 0.260f, 72, 0.001f, 0.020f, 70, {  600, 5000, 48000 } },
    SLAP   = {  890, 0.018f, 70, 0.000f, 0.010f, 72, { 1200, 8000, 48000 } },
    AIR    = {    0, 0.010f,  0, 0.030f, 0.140f, 62, {  900, 5200, 20000 } }, /* it goes off */
    WOOD   = {  340, 0.085f, 82, 0.000f, 0.018f, 80, {  500, 6000, 48000 } },
    SHAFT  = {  760, 0.120f, 64, 0.001f, 0.010f, 50, {  800, 4000, 48000 } }, /* that quivers */
    STRAW  = {  118, 0.045f, 76, 0.001f, 0.045f, 76, {  200, 2600, 30000 } },
    SOIL   = {   92, 0.050f, 72, 0.002f, 0.040f, 70, {  150, 1500, 40000 } },
    STONE  = { 2900, 0.090f, 78, 0.000f, 0.012f, 76, { 2500, 9000, 48000 } },
    PAPER  = {  420, 0.012f, 66, 0.000f, 0.022f, 74, { 1200, 8500, 30000 } },
    CORD   = {  520, 0.030f, 70, 0.000f, 0.012f, 70, { 1000, 7000, 48000 } },
    WATER  = {  640, 0.060f, 70, 0.002f, 0.090f, 74, {  600, 6500,  9000 } };
/* clang-format on */

static void add(ArrowSounds *sounds, const StruckSound *sound, Vec3 at, float hardness,
                const Ears *ears, SoundStep *out);
static void hear_knock(ArrowSounds *sounds, const ArrowKnock *knock, const Ears *ears,
                       SoundStep *out);

void arrow_sounds_init(ArrowSounds *sounds, const Sim *sim) {
    *sounds = (ArrowSounds){ .shots = sim->archery.shots, .heard = sim->arrows.knocked };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 9));
}

void arrow_sounds_hear(ArrowSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    if (sounds->shots != sim->archery.shots) {
        sounds->shots = sim->archery.shots;
        const float hard = yumi_speed_mps(sim->archery.pose.string_m.at) /
                           yumi_speed_mps(YUMI_DRAW_M);
        const Vec3 bow = sim->archery.bow.grip;
        add(sounds, &HUM, bow, hard, ears, out);
        add(sounds, &SLAP, bow, hard, ears, out);
        add(sounds, &AIR, bow, hard, ears, out);
    }
    const Arrows *arrows = &sim->arrows;
    if (arrows->knocked - sounds->heard > ARROW_KNOCKS) {
        sounds->heard = arrows->knocked - ARROW_KNOCKS;
    }
    for (; sounds->heard != arrows->knocked; sounds->heard++) {
        hear_knock(sounds, &arrows->knocks[sounds->heard % ARROW_KNOCKS], ears, out);
    }
}

static void hear_knock(ArrowSounds *sounds, const ArrowKnock *knock, const Ears *ears,
                       SoundStep *out) {
    const float hard = fmaxf(knock->energy_j / TABLE_J, SOFTEST);
    switch (knock->what) {
    case ARROW_IN_WOOD:
        add(sounds, &WOOD, knock->at, hard, ears, out);
        add(sounds, &SHAFT, knock->at, hard, ears, out);
        break;
    case ARROW_IN_STRAW: add(sounds, &STRAW, knock->at, hard, ears, out); break;
    case ARROW_IN_SOIL: add(sounds, &SOIL, knock->at, hard, ears, out); break;
    case ARROW_OFF_STONE: add(sounds, &STONE, knock->at, hard, ears, out); break;
    case ARROW_THROUGH_PAPER: add(sounds, &PAPER, knock->at, 1, ears, out); break;
    case ARROW_CUTS_CORD: add(sounds, &CORD, knock->at, 1, ears, out); break;
    case ARROW_IN_WATER: add(sounds, &WATER, knock->at, hard, ears, out); break;
    }
}

static void add(ArrowSounds *sounds, const StruckSound *sound, Vec3 at, float hardness,
                const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, hardness);
        ears_place(ears, at, strike);
    }
}
