#include "sword_sounds.h"

#include "footing.h"
#include "hero_sword_draw.h"
#include "struck.h"

/* The air behind a rod breaks into eddies, St U / d of them a second, and each pushes on it: the
 * tone of a wire in the wind (Strouhal), whose power goes with U^6 (Curle, Phillips: a dipole).
 * Swords are made to sound that way in Selfridge et al. 2017 and 2018. Known from memory, the
 * papers could not be opened. */
#define STROUHAL 0.2f
#define BLADE_THICK_M 0.007f /* what the air meets when the edge goes first ... */
#define BLADE_WIDE_M 0.030f  /* ... and when the flat does */
#define SWING_POWER 3.0f     /* the pressure goes with U^3 */
/* TASTE: how loud a cut is whose tip goes this fast, a good one of hers */
#define SWING_TABLE_MPS 23.0f
#define SWING_MOST_MPS 28.0f /* no arm is faster; hers in the fight would drown its own blow */
#define SWING_TONE_DB 60.0f
#define SWING_NOISE_DB 67.0f
#define SWING_FROM_MPS 6.0f /* 35 dB less: not heard */
#define SWING_RISE_S 0.012f /* each step is one puff that runs into the next */
#define SWING_FADE_S 0.022f

/* Steel along wood: the blade goes in and out on its back. */
#define SLIDE_FROM_MPS 0.1f
#define SLIDE_TABLE_MPS 2.0f
#define SLIDE_MAX_MPS 3.0f
#define SLIDE_POWER 1.7f     /* put away slowly it is soft, drawn fast it hisses */
#define TIP_LEAVES_M 0.14f   /* the less of it is inside, the less there is to rub */
#define GUARD_MEETS_M 0.006f /* so near its mouth the collar of the blade wedges in it */
/* As she runs the blade still works in its sheath, by up to 14 mm: that makes no sound. */
#define WELL_OUT_M 0.05f
#define PLACED_M 0.3f /* so far home in one step: she was put elsewhere, and her sword on her */

/* A blow is as loud as the root of the energy it takes: that is its momentum. */
#define BLOW_TABLE_J 40.0f
#define WOOD_TABLE_M 0.08f /* half the thickness of the post that WOOD_HIT is */
#define WOOD_MIN_HZ 110.0f
#define WOOD_MAX_HZ 700.0f
/* The blade as a rod that her hands hold at one end and that bends edgewise, 5050 m/s for steel:
 * (b_n)^2 / (2 pi) * (30 mm / sqrt(18)) * 5050 / (0.71 m)^2, for the third to the sixth way to
 * bend. Those below say little on a small speaker. How long it rings in two hands is TASTE. */
#define BLADE_MODES 4
static const float BLADE_HZ[BLADE_MODES] = { 697, 1366, 2258, 3373 };
static const float BLADE_DB[BLADE_MODES] = { 62, 63, 61, 57 };
#define RING_S 0.20f      /* the lowest of them; the others the shorter the higher */
#define RING_KNOCKED 0.6f /* a loose stone gives way: a weaker ring */
#define RING_IN_WOOD_S 0.03f

/* the blade comes out of the kerf */
#define CREAK_FROM_MPS 0.05f
#define CREAK_TABLE_MPS 0.7f

#define MOWN_TABLE_SHOOTS 100.0f

#define CLOTH_FROM_RADPS 5.0f
#define CLOTH_TABLE_RADPS 8.0f
#define CLOTH_EVERY_STEPS 3

/* All levels TASTE: no measurements of any of these were found. */
/* clang-format off */
static const StruckSound
    SLIDE       = {    0, 0.010f,  0, 0.008f, 0.020f, 66, { 1200, 6500, 20000 } },
    GUARD_CLICK = { 2300, 0.010f, 60, 0.000f, 0.004f, 62, { 2000, 9000, 48000 } },
    GUARD_KNOCK = {  430, 0.016f, 60, 0.001f, 0.010f, 54, {  300, 2500, 48000 } },
    WOOD_HIT    = {  230, 0.040f, 70, 0.001f, 0.022f, 70, {  300, 3200, 48000 } },
    STONE_HIT   = { 1800, 0.004f, 64, 0.000f, 0.007f, 71, { 1500, 9500, 48000 } },
    DULL_HIT    = {  120, 0.030f, 66, 0.002f, 0.025f, 68, {  250, 1800, 48000 } },
    CREAK       = {    0, 0.010f,  0, 0.004f, 0.012f, 56, {  700, 3800,  1500 } },
    MOWN        = {    0, 0.010f,  0, 0.003f, 0.028f, 64, { 1800, 9000,  6000 } },
    CLOTH       = {    0, 0.010f,  0, 0.025f, 0.050f, 46, {  900, 5000, 12000 } };
/* clang-format on */

static void look_anew(SwordSounds *sounds, const Sim *sim);
static void hear_sheath(SwordSounds *sounds, const HeroSword *sword, const Ears *ears,
                        SoundStep *out);
static void hear_swing(SwordSounds *sounds, const SwordSweep *sweep, const Ears *ears,
                       SoundStep *out);
static void hear_blow(SwordSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out);
static void hear_wood(SwordSounds *sounds, const Shape *thing, const BladeStrike *strike,
                      const Ears *ears, SoundStep *out);
static void ring_blade(SwordSounds *sounds, const BladeStrike *strike, float part, float ring_s,
                       const Ears *ears, SoundStep *out);
static void hear_cloth(SwordSounds *sounds, const Skeleton *body, const Ears *ears, SoundStep *out);
static float hardness_of(const BladeStrike *strike);
static SoundStrike *add(SwordSounds *sounds, const StruckSound *sound, float hardness, Vec3 at,
                        const Ears *ears, SoundStep *out);
static float out_of_sheath_m(const HeroSword *sword);
static float moved_mps(Vec3 from, Vec3 to);

void sword_sounds_init(SwordSounds *sounds, const Sim *sim) {
    *sounds = (SwordSounds){ 0 };
    rng_seed(&sounds->rng, hash_u32(sim_seed(sim) + 2));
    look_anew(sounds, sim);
}

void sword_sounds_hear(SwordSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    const HeroSword *sword = &sim->sword;
    if (sounds->out_m - out_of_sheath_m(sword) > PLACED_M) {
        look_anew(sounds, sim);
        return;
    }
    if (sword->steps_since_strike == 0) {
        hear_blow(sounds, sim, ears, out);
    }
    hear_sheath(sounds, sword, ears, out);
    if (sounds->out_m == BLADE_M) {
        hear_swing(sounds, &sword->sweep, ears, out);
    }
    const float pulled_mps = moved_mps(sword->sweep.prev_base, sword->sweep.base);
    if (sword->stuck_s > 0 && sword->steps_since_strike > 0 && pulled_mps > CREAK_FROM_MPS) {
        add(sounds, &CREAK, pulled_mps / CREAK_TABLE_MPS, sword->last_strike.at, ears, out);
    }
    hear_cloth(sounds, &sim->gait.body, ears, out);
}

void sword_sounds_mow(SwordSounds *sounds, Vec3 at, float shoots, const Ears *ears,
                      SoundStep *out) {
    if (shoots > 0) {
        add(sounds, &MOWN, shoots / MOWN_TABLE_SHOOTS, at, ears, out);
    }
}

static void look_anew(SwordSounds *sounds, const Sim *sim) {
    sounds->out_m = out_of_sheath_m(&sim->sword);
    sounds->is_out = sounds->out_m > WELL_OUT_M;
    sounds->chest_fwd = sim->gait.body.chest.fwd;
}

static void hear_sheath(SwordSounds *sounds, const HeroSword *sword, const Ears *ears,
                        SoundStep *out) {
    const float was_m = sounds->out_m, out_m = out_of_sheath_m(sword);
    const float slides_mps = fminf(fabsf(out_m - was_m) * SIM_HZ, SLIDE_MAX_MPS);
    const Vec3 mouth = sword->sheath.mouth;
    sounds->out_m = out_m;
    sounds->is_out = sounds->is_out || out_m > WELL_OUT_M;
    if (!sounds->is_out) {
        return;
    }
    if (slides_mps > SLIDE_FROM_MPS) {
        const float inside = clampf((BLADE_M - out_m) / TIP_LEAVES_M, 0, 1);
        add(sounds, &SLIDE, inside * powf(slides_mps / SLIDE_TABLE_MPS, SLIDE_POWER), mouth, ears,
            out);
    }
    if (out_m <= GUARD_MEETS_M) {
        sounds->is_out = false;
        add(sounds, &GUARD_CLICK, 1, mouth, ears, out);
        add(sounds, &GUARD_KNOCK, 1, mouth, ears, out);
    }
}

static void hear_swing(SwordSounds *sounds, const SwordSweep *sweep, const Ears *ears,
                       SoundStep *out) {
    SoundStrike *puff = sweep->tip_mps > SWING_FROM_MPS ? sound_step_add(out) : NULL;
    if (!puff) {
        return;
    }
    const Vec3 goes = vec3_norm(vec3_sub(sweep->tip, sweep->prev_tip));
    const float edge_on = vec3_dot(goes, sweep->edge); /* the back is as thin as the edge */
    const float flat_on = sqrtf(fmaxf(1 - edge_on * edge_on, 0));
    const float across_m = lerpf(BLADE_THICK_M, BLADE_WIDE_M, flat_on);
    const float eddies_hz = STROUHAL * sweep->tip_mps / across_m;
    /* a wider wake is a stronger one */
    const float level = powf(fminf(sweep->tip_mps, SWING_MOST_MPS) / SWING_TABLE_MPS, SWING_POWER) *
                        sqrtf(across_m / BLADE_THICK_M) * struck_varied(&sounds->rng, 0.1f);
    *puff = (SoundStrike){ .rise_s = SWING_RISE_S,
                           .tone_pa = level * sqrtf(2) * struck_pascals(SWING_TONE_DB),
                           .tone_hz = eddies_hz,
                           .tone_fade_s = SWING_FADE_S,
                           .noise_pa = level * struck_pascals(SWING_NOISE_DB),
                           .noise_fade_s = SWING_FADE_S,
                           /* slower towards the guard, finer eddies in the coarse ones */
                           .noise = { 0.7f * eddies_hz, 2.5f * eddies_hz, SOUND_HZ } };
    ears_place(ears, sweep->tip, puff);
}

/* of the thing and of the blade */
static void hear_blow(SwordSounds *sounds, const Sim *sim, const Ears *ears, SoundStep *out) {
    const BladeStrike *strike = &sim->sword.last_strike;
    const float hardness = hardness_of(strike);
    if (strike->collider == COLLIDER_NONE) { /* a loose stone */
        add(sounds, &STONE_HIT, hardness, strike->at, ears, out);
        ring_blade(sounds, strike, RING_KNOCKED, RING_S, ears, out);
        return;
    }
    const Collider *thing = colliders_get(&sim->colliders, strike->collider);
    if (surface_is_hollow(&thing->surface)) { /* bamboo_sounds.c: no steel rings in it */
        return;
    }
    const FootingKind kind = footing_of_surface(&thing->surface);
    if (kind == FOOTING_WOOD) {
        hear_wood(sounds, &thing->shape, strike, ears, out);
    } else if (kind == FOOTING_STONE) {
        add(sounds, &STONE_HIT, hardness, strike->at, ears, out);
        ring_blade(sounds, strike, 1, RING_S, ears, out);
    } else {
        add(sounds, &DULL_HIT, hardness, strike->at, ears, out);
    }
}

/* the thicker the lower */
static void hear_wood(SwordSounds *sounds, const Shape *thing, const BladeStrike *strike,
                      const Ears *ears, SoundStep *out) {
    const float half_m = thing->radius_m + fminf(thing->half_m.x, thing->half_m.y);
    SoundStrike *hit = add(sounds, &WOOD_HIT, hardness_of(strike), strike->at, ears, out);
    if (hit) {
        hit->tone_hz = clampf(hit->tone_hz * WOOD_TABLE_M / half_m, WOOD_MIN_HZ, WOOD_MAX_HZ);
    }
    ring_blade(sounds, strike, 0.3f, RING_IN_WOOD_S, ears, out);
}

static void ring_blade(SwordSounds *sounds, const BladeStrike *strike, float part, float ring_s,
                       const Ears *ears, SoundStep *out) {
    for (int32_t i = 0; i < BLADE_MODES; i++) {
        const StruckSound mode = { .tone_hz = BLADE_HZ[i],
                                   .tone_fade_s = ring_s * BLADE_HZ[0] / BLADE_HZ[i],
                                   .tone_db = BLADE_DB[i] };
        SoundStrike *tone = add(sounds, &mode, hardness_of(strike), strike->at, ears, out);
        if (tone) {
            tone->tone_pa *= part;
            tone->tone_hz = BLADE_HZ[i]; /* it is always the same blade */
        }
    }
}

/* the skirts and sleeves that come round after her */
static void hear_cloth(SwordSounds *sounds, const Skeleton *body, const Ears *ears,
                       SoundStep *out) {
    const Vec3 fwd = body->chest.fwd;
    const float turns_radps = vec3_len(vec3_sub(fwd, sounds->chest_fwd)) * SIM_HZ;
    sounds->chest_fwd = fwd;
    sounds->cloth_in_steps -= sounds->cloth_in_steps > 0;
    if (sounds->cloth_in_steps == 0 && turns_radps > CLOTH_FROM_RADPS) {
        sounds->cloth_in_steps = CLOTH_EVERY_STEPS;
        add(sounds, &CLOTH, turns_radps / CLOTH_TABLE_RADPS, body->joint[JOINT_PELVIS], ears, out);
    }
}

static float hardness_of(const BladeStrike *strike) {
    return sqrtf(fmaxf(strike->energy_j, 0) / BLOW_TABLE_J);
}

/* or NULL when the step is full */
static SoundStrike *add(SwordSounds *sounds, const StruckSound *sound, float hardness, Vec3 at,
                        const Ears *ears, SoundStep *out) {
    SoundStrike *strike = sound_step_add(out);
    if (strike) {
        *strike = struck(&sounds->rng, sound, hardness);
        ears_place(ears, at, strike);
    }
    return strike;
}

static float out_of_sheath_m(const HeroSword *sword) {
    const SwordHold hold = { sword->sweep.base, sword->axes };
    return hero_sword_out_m(&hold, &sword->sheath);
}

static float moved_mps(Vec3 from, Vec3 to) {
    return vec3_len(vec3_sub(to, from)) * SIM_HZ;
}
