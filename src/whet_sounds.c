#include "whet_sounds.h"

#include <math.h>

#include "clock.h"
#include "struck.h"

#define RUB_EVERY_STEPS 3 /* one puff runs into the next: no beat in it */
#define RUB_TABLE_MPS 0.40f
#define RUN_EVERY_STEPS 4
/* when in what she does a thing touches another; whet_pose.c has the ways */
#define STAND_AT_S (0.86f * 1.9f)
#define STONE_AT_S (0.74f * 1.9f)
#define DIPS_AT_S 1.27f

/* TASTE: all levels, against the sword's own sounds; no recording was measured */
/* clang-format off */
static const StruckSound
    RUBS     = {    0, 0.010f,  0, 0.034f, 0.050f, 57, {  700, 4200, 30000 } },
    SCRAPES  = {    0, 0.010f,  0, 0.003f, 0.018f, 63, { 2200, 9500,   900 } },
    SET_DOWN = {  260, 0.030f, 58, 0.001f, 0.020f, 56, {  250, 2200, 48000 } },
    LAID_ON  = {    0, 0.010f,  0, 0.002f, 0.012f, 50, { 1200, 4500, 48000 } },
    DIPS     = {  520, 0.050f, 50, 0.010f, 0.070f, 54, {  400, 2600,  9000 } },
    RUNS     = {    0, 0.010f,  0, 0.010f, 0.040f, 51, {  900, 5200,  2600 } },
    DROP     = { 1450, 0.012f, 44, 0.000f, 0.006f, 40, { 1500, 6000, 48000 } };
/* clang-format on */

static void add(WhetSounds *sounds, const StruckSound *sound, float hardness, Vec3 at,
                const Ears *ears, SoundStep *out);
static bool passes(const Whetstone *whet, WhetDoing doing, float at_s);

void whet_sounds_init(WhetSounds *sounds, uint32_t seed) {
    *sounds = (WhetSounds){ 0 };
    rng_seed(&sounds->rng, seed ^ 0x3e7u);
}

void whet_sounds_hear(WhetSounds *sounds, const Whetstone *whet, const Ears *ears,
                      SoundStep *out) {
    if (!whetstone_runs(whet)) {
        return;
    }
    const Vec3 stone = whetstone_place(
        whet, (Vec3){ WHET_STAND_AT_M.x, WHET_STAND_AT_M.y, WHET_STONE_TOP_M });
    sounds->rubs_in_steps -= sounds->rubs_in_steps > 0;
    sounds->runs_in_steps -= sounds->runs_in_steps > 0;
    if (whet->rubs_mps > 0.02f && sounds->rubs_in_steps == 0) {
        const float hard = powf(whet->rubs_mps / RUB_TABLE_MPS, 2.0f);
        sounds->rubs_in_steps = RUB_EVERY_STEPS;
        add(sounds, &RUBS, hard * (1 - 0.5f * whet->scratches), stone, ears, out);
        if (rng_range(&sounds->rng, 0, 1) < whet->scratches) {
            add(sounds, &SCRAPES, whet->scratches * hard * rng_range(&sounds->rng, 0.3f, 1.6f),
                stone, ears, out);
        }
    }
    if (whet->pours && sounds->runs_in_steps == 0) {
        sounds->runs_in_steps = RUN_EVERY_STEPS;
        add(sounds, &RUNS, 1, stone, ears, out);
    }
    if (whet->landed.on_ground > 0 && !whet->pours) {
        add(sounds, &DROP, 1, whet->landed.at, ears, out);
    }
    if (passes(whet, WHET_KNEELS, STAND_AT_S) || passes(whet, WHET_SETS, STONE_AT_S)) {
        add(sounds, &SET_DOWN, 1, stone, ears, out);
    }
    if (passes(whet, WHET_WETS, DIPS_AT_S)) {
        const Vec3 water = whetstone_place(whet, (Vec3){ 0.87f, 0.28f, whet->water_m });
        add(sounds, &DIPS, 1, water, ears, out);
    }
    if (whet->doing == WHET_GRINDS && whet->doing_s == 0) {
        add(sounds, &LAID_ON, 1, stone, ears, out);
    }
}

static void add(WhetSounds *sounds, const StruckSound *sound, float hardness, Vec3 at,
                const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, hardness);
        ears_place(ears, at, strike);
    }
}

static bool passes(const Whetstone *whet, WhetDoing doing, float at_s) {
    return whet->doing == doing && whet->doing_s >= at_s && whet->doing_s - SIM_DT_S < at_s;
}
