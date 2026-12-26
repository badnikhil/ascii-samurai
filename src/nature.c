#include "nature.h"

/* the footsteps have seed + 1 */
enum { SEED_SURF = 2, SEED_POND, SEED_RAIN, SEED_INSECTS, SEED_BIRDS, SEED_RIVER, SEED_KNOCKER };

#define SNOW_IS_FELT_M 0.08f /* deeper snow swallows no more */
#define SNOW_HUSHES 0.65f    /* so much of the pressure, 9 dB; an estimate */

static void hush_by_snow(const Snow *snow, SoundStep *out);

void nature_init(Nature *nature, const Sim *sim) {
    const uint32_t seed = sim_seed(sim);
    nature->around = (Surroundings){ 0 };
    surf_init(&nature->surf, hash_u32(seed + SEED_SURF));
    pond_sound_init(&nature->pond, hash_u32(seed + SEED_POND));
    rain_sound_init(&nature->rain, hash_u32(seed + SEED_RAIN));
    insects_init(&nature->insects, hash_u32(seed + SEED_INSECTS));
    birds_init(&nature->birds, hash_u32(seed + SEED_BIRDS));
    river_sound_init(&nature->river, hash_u32(seed + SEED_RIVER));
    knocker_sound_init(&nature->knocker, hash_u32(seed + SEED_KNOCKER));
}

void nature_hear(Nature *nature, const HearingFrom *from, SoundStep *out) {
    const Sim *sim = from->sim;
    const Ears ears = hearing_ears(from);
    surroundings_follow(&nature->around, sim, from->paved_at, (Vec2){ ears.at.x, ears.at.y });
    knocker_sound_hear(&nature->knocker, &sim->knocker, &ears, out);
    surf_hear(&nature->surf, sim, &ears, out);
    pond_sound_hear(&nature->pond, sim, &nature->around, &ears, out);
    rain_sound_hear(&nature->rain, sim, &nature->around, &ears, out);
    insects_hear(&nature->insects, sim, &ears, out);
    river_sound_hear(&nature->river, sim, &ears, out);
    birds_hear(&nature->birds, sim, &ears, out);
    hush_by_snow(&sim->snow, out);
}

/* Fresh snow swallows sound as a thick felt does: nothing comes back from the ground, and what is
 * far off is lost. The wind at her own ears stays. */
static void hush_by_snow(const Snow *snow, SoundStep *out) {
    const float left = 1 - SNOW_HUSHES * fminf(snow_open_depth_m(snow, 1) / SNOW_IS_FELT_M, 1);
    for (int32_t i = 0; i < SOUND_BEDS; i++) {
        if (i != SOUND_BED_WIND) {
            out->bed[i].pa.left *= left;
            out->bed[i].pa.right *= left;
        }
    }
}
