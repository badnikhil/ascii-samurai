#include "bamboo_sounds.h"

#include "hash.h"
#include "struck.h"

/* A culm is a row of closed tubes. The air in one that is closed at both ends sings with c / 2 L,
 * in one that was cut open with c / 4 L; joints are some 25 to 40 cm long. The wall rings with a
 * pitch that goes with its thickness over the square of the radius, so with 1 / r for bamboo of
 * any size; dry wood, green or not, is still within some hundredths of a second. */
#define TABLE_RADIUS_M 0.02f
#define LEAST_HZ 260.0f
#define MOST_HZ 1500.0f
#define CUT_TABLE_J 9.0f /* a culm of 3.5 cm */
#define KNOCK_TABLE_MPS 2.0f
#define THUD_TABLE_MPS 5.0f
#define HEARD_MAX 5 /* blows of a step: the rest is drowned by them */

/* leaves through the air */
#define SWISH_FROM_MPS 1.5f
#define SWISH_TABLE_MPS 6.0f
#define SWISH_EVERY 4 /* steps; each fades into the next */
#define SWISH_POWER 1.5f
#define SWISH_PARTS 3

/* All levels TASTE: no measurements were found. */
/* clang-format off */
static const StruckSound
    CRACK  = {    0, 0.010f,  0, 0.000f, 0.006f, 74, { 1800, 9000, 48000 } }, /* the fibres */
    OPENED = {  560, 0.050f, 66, 0.001f, 0.020f, 58, {  500, 2500, 48000 } }, /* the hollow */
    WALL   = {  900, 0.022f, 62, 0.000f, 0.006f, 58, {  900, 4500, 48000 } }, /* of the culm */
    BITES  = {  420, 0.030f, 64, 0.001f, 0.012f, 66, {  500, 3000, 48000 } },
    THUD   = {   95, 0.060f, 66, 0.003f, 0.045f, 64, {  120,  900, 48000 } },
    LITTER = {    0, 0.010f,  0, 0.010f, 0.130f, 56, { 1500, 8000,  7000 } }, /* dry leaves */
    SWISH  = {    0, 0.010f,  0, 0.045f, 0.090f, 50, { 1300, 7000, 14000 } };
/* clang-format on */

static void hear_one(BambooSounds *sounds, const BambooKnock *knock, const Ears *ears,
                     SoundStep *out);
static void hear_leaves(BambooSounds *sounds, const Bamboo *bamboo, const Ears *ears,
                        SoundStep *out);
static void add(BambooSounds *sounds, const StruckSound *sound, const Vec3 *at, float hardness,
                float higher, const Ears *ears, SoundStep *out);

void bamboo_sounds_init(BambooSounds *sounds, const Sim *sim) {
    *sounds = (BambooSounds){ .heard = sim->bamboo.knocked };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 7));
}

void bamboo_sounds_hear(BambooSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const Bamboo *bamboo = &sim->bamboo;
    const uint32_t fresh = bamboo->knocked - sounds->heard;
    const uint32_t count = fresh < HEARD_MAX ? fresh : HEARD_MAX;
    /* the oldest of a step first: the cuts */
    for (uint32_t i = 0; i < count; i++) {
        hear_one(sounds, &bamboo->knocks[(sounds->heard + i) % BAMBOO_KNOCKS], ears, out);
    }
    sounds->heard = bamboo->knocked;
    if (bamboo->step % SWISH_EVERY == 0) {
        hear_leaves(sounds, bamboo, ears, out);
    }
}

static void hear_one(BambooSounds *sounds, const BambooKnock *knock, const Ears *ears,
                     SoundStep *out) {
    const float higher = TABLE_RADIUS_M / fmaxf(knock->radius_m, 0.004f);
    const float hard = knock->speed_mps;
    const Vec3 *at = &knock->at_m;
    switch (knock->kind) {
    case BAMBOO_CUT:
        add(sounds, &CRACK, at, hard * hard / CUT_TABLE_J, 1, ears, out);
        add(sounds, &OPENED, at, hard * hard / CUT_TABLE_J, sqrtf(higher), ears, out);
        break;
    case BAMBOO_NOTCH: add(sounds, &BITES, at, hard * hard / CUT_TABLE_J, higher, ears, out); break;
    case BAMBOO_KNOCK: /* the thicker has more behind it */
        add(sounds, &WALL, at, hard / KNOCK_TABLE_MPS / higher, higher, ears, out);
        break;
    case BAMBOO_THUD:
        add(sounds, &THUD, at, hard / THUD_TABLE_MPS / higher, 1, ears, out);
        add(sounds, &LITTER, at, hard / THUD_TABLE_MPS, 1, ears, out);
        break;
    }
}

/* the crowns that move, each as loud as its speed; so many at most are told apart */
static void hear_leaves(BambooSounds *sounds, const Bamboo *bamboo, const Ears *ears,
                        SoundStep *out) {
    int32_t heard = 0;
    for (int32_t i = 0; i < bamboo_parts_count(bamboo) && heard < SWISH_PARTS; i++) {
        const BambooPart *part = &bamboo->parts[i];
        const Vec3 vel = part->vel[BAMBOO_PART_NODES - 2];
        const float mps = vec3_len(vel);
        if (part->to == 1 && mps > SWISH_FROM_MPS) {
            const Vec3 crown = bamboo_part_at(part, BAMBOO_PART_NODES - 2);
            add(sounds, &SWISH, &crown, powf(mps / SWISH_TABLE_MPS, SWISH_POWER), 1, ears, out);
            heard++;
        }
    }
}

/* higher: the pitch against that of the table */
static void add(BambooSounds *sounds, const StruckSound *sound, const Vec3 *at, float hardness,
                float higher, const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, fminf(hardness, 4));
        strike->tone_hz = sound->tone_hz < LEAST_HZ
                              ? strike->tone_hz
                              : clampf(strike->tone_hz * higher, LEAST_HZ, MOST_HZ);
        ears_place(ears, *at, strike);
    }
}
