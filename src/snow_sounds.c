#include "snow_sounds.h"

#include <math.h>

#include "hash.h"
#include "struck.h"

#define LUMP_TABLE_KG 2.5f
#define BOUGH_TABLE_KG 12.0f

/* All levels TASTE: no measurements were found. Snow on snow is dull and has no ring. */
/* clang-format off */
static const StruckSound
    THUMP = { 62, 0.090f, 72, 0.006f, 0.080f, 68, {  60,  520, 48000 } }, /* a lump, on the ground */
    SLIDE = {  0, 0.010f,  0, 0.500f, 0.700f, 74, { 180, 1900, 48000 } }, /* the slab, down the straw */
    FLUMP = {  0, 0.010f,  0, 0.060f, 0.260f, 66, { 220, 2600, 48000 } }; /* the load of boughs */
/* clang-format on */

static void add(SnowSounds *sounds, const StruckSound *sound, Vec3 at, float hardness,
                const Ears *ears, SoundStep *out);

void snow_sounds_init(SnowSounds *sounds, const Sim *sim) {
    *sounds = (SnowSounds){ .heard = sim->snow_air.thudded, .slid = sim->snow_roofs.slid };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 9));
}

void snow_sounds_hear(SnowSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const SnowAir *air = &sim->snow_air;
    const SnowRoofs *roofs = &sim->snow_roofs;
    if (air->thudded - sounds->heard > SNOW_THUDS) {
        sounds->heard = air->thudded - SNOW_THUDS;
    }
    for (; sounds->heard != air->thudded; sounds->heard++) {
        const SnowThud *thud = &air->thuds[sounds->heard % SNOW_THUDS];
        add(sounds, thud->is_slab ? &THUMP : &FLUMP, thud->at,
            thud->kg / (thud->is_slab ? LUMP_TABLE_KG : BOUGH_TABLE_KG), ears, out);
    }
    if (roofs->slid != sounds->slid && roofs->slid > 0) {
        const RoofLotPlace *place = &roofs->slabs[(roofs->slid - 1) % ROOF_SLABS].place;
        add(sounds, &SLIDE, (Vec3){ place->eave_m.x, place->eave_m.y, place->eave_z_m }, 1, ears,
            out);
    }
    sounds->slid = roofs->slid;
}

static void add(SnowSounds *sounds, const StruckSound *sound, Vec3 at, float hardness,
                const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, clampf(hardness, 0.2f, 3));
        ears_place(ears, at, strike);
    }
}
