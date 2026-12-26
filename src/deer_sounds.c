#include "deer_sounds.h"

#include <string.h>

#include "struck.h"

#define HEARD_M 40.0f
#define LEG_SHARE 0.06f /* of its mass stops with a hoof: that of a heel in footsteps.c */
#define COMES_DOWN 0.22f /* and with this share of its speed */
#define SOFTEST_MPS 0.12f
#define TABLE_NS 1.9f /* the blow the table holds for: her heel at a walk */
#define DULLER_PER_GRASS_M 5.0f
#define SQUEAKS_HIGHER 1.35f /* a fawn */

/* Small and hard, so shorter and a little higher than a sole of straw; all levels are taste. The
 * call: sika warn with a short sharp whistle; pitch and length by ear, nothing was measured. */
/* clang-format off */
static const StruckSound HOOF_ON[FOOTING_KINDS] = {
    [FOOTING_SOIL]     = {  92, 0.030f, 63, 0.001f, 0.018f, 64, {  250,  2600, 12000 } },
    [FOOTING_SAND]     = {  70, 0.025f, 53, 0.008f, 0.050f, 61, {  500,  4500, 20000 } },
    [FOOTING_WET_SAND] = {  85, 0.028f, 59, 0.004f, 0.035f, 63, {  300,  2800, 12000 } },
    [FOOTING_STONE]    = { 620, 0.008f, 63, 0.000f, 0.008f, 69, {  900,  7500, 48000 } },
    [FOOTING_PEBBLES]  = { 480, 0.008f, 58, 0.002f, 0.050f, 67, { 1500,  8500,   900 } },
    [FOOTING_WOOD]     = { 210, 0.045f, 67, 0.001f, 0.014f, 66, {  400,  4200, 48000 } },
    [FOOTING_WATER]    = { 620, 0.025f, 59, 0.012f, 0.110f, 66, {  450,  5200,  2500 } },
};
static const StruckSound GRASS = { 0, 0.010f, 0, 0.010f, 0.055f, 58, { 1300, 6800, 2600 } };
static const StruckSound CALL = { 2350, 0.045f, 74, 0.012f, 0.060f, 58, { 1800, 5200, 30000 } };
/* clang-format on */

static void add(DeerSounds *sounds, const StruckSound *sound, float hardness, Vec3 at,
                const Ears *ears, SoundStep *out);

void deer_sounds_init(DeerSounds *sounds, const Sim *sim) {
    *sounds = (DeerSounds){ .heard = sim->deer.calls };
    memset(sounds->is_down, true, sizeof sounds->is_down);
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 6));
}

void deer_sounds_hear(DeerSounds *sounds, const Sim *sim, PavedAt paved_at, const Ears *ears,
                      SoundStep *out) {
    const DeerHerd *herd = &sim->deer;
    if (herd->calls != sounds->heard && herd->count > 0) {
        sounds->heard = herd->calls;
        const Vec3 at = herd->deer[herd->caller].gait.pose.at[DEER_NOSE];
        const int32_t first = out->strike_count;
        StruckSound call = CALL;
        call.tone_hz *= herd->deer[herd->caller].kind == DEER_FAWN ? SQUEAKS_HIGHER : 1;
        add(sounds, &call, 1, at, ears, out);
        if (out->strike_count > first) { /* it rises, and breaks off */
            SoundStrike *whistle = &out->strikes[first];
            whistle->hold_s = 0.16f;
            whistle->tone_to_hz = 1.3f * whistle->tone_hz;
        }
    }
    for (int32_t i = 0; i < herd->count && herd->asleep_s <= 0; i++) {
        const Deer *deer = &herd->deer[i];
        const float goes_mps = SOFTEST_MPS + COMES_DOWN * deer->walker.speed_mps;
        const float hardness = LEG_SHARE * DEER_BUILD[deer->kind].mass_kg * goes_mps / TABLE_NS;
        const bool is_near = vec3_len(vec3_sub(deer->body.pos, ears->at)) < HEARD_M;
        for (int32_t k = 0; k < HOOF_COUNT; k++) {
            const DeerHoof *hoof = &deer->gait.hoof[k];
            if (is_near && hoof->planted && !sounds->is_down[i][k]) {
                const Footing ground = footing_of_ground(sim, paved_at, hoof->at);
                add(sounds, &HOOF_ON[ground.kind],
                    hardness / (1 + DULLER_PER_GRASS_M * ground.grass_m), hoof->at, ears, out);
                if (ground.grass_m > 0) {
                    add(sounds, &GRASS, hardness, hoof->at, ears, out);
                }
            }
            sounds->is_down[i][k] = hoof->planted;
        }
    }
}

static void add(DeerSounds *sounds, const StruckSound *sound, float hardness, Vec3 at,
                const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, hardness);
        strike->is_choir = true; /* they never take a voice from her */
        ears_place(ears, at, strike);
    }
}
