#include "footsteps.h"

#include "physics_constants.h"

/* The part of her mass that stops with the foot when the heel comes down first, and when the ball
 * does: 6.8 and 1.7 % (Lieberman et al. 2010, Nature 463:531). A runner's foot that lands flat gets
 * that of the heel: an assumption, it is somewhere between the two. */
#define HEEL_MASS_SHARE 0.068f
#define BALL_MASS_SHARE 0.017f
/* the levels of the table hold for a heel that is landed on this fast: a walk's */
#define TABLE_MPS 0.5f
/* a foot that is only put down, with no way on her, still takes her weight; an assumption */
#define SOFTEST_MPS 0.2f
#define FLAT_RAD 0.01f
#define DULLER_PER_GRASS_M 8.0f /* grass between the sole and the ground */
#define GRASS_FULL_M 0.4f       /* more under a sole sounds no louder */
/* TASTE: from a tiptoe to the landing after a jump her steps have 6 parts in 10 of their true range
 * in dB, or whoever turns the sound up for the one is hit by the other. 1 is the true range. */
#define RANGE_POWER 0.6f
/* a harder blow is a shorter one: the time of a contact goes with v^(-1/5) (Hertz) */
#define SHORTER_POWER 0.2f
#define VARIES_PITCH 0.12f /* each way */
#define VARIES_LEVEL 0.25f
#define VARIES_FADE 0.2f
/* scraping */
#define SCRAPE_EVERY_STEPS 2
#define SCRAPE_RISE_S 0.02f
#define SCRAPE_FADE_S 0.045f
#define SCRAPE_FROM_MPS 0.3f
#define SCRAPE_TABLE_MPS 1.0f /* the levels of the table hold for a foot that slides this fast */
#define SCRAPE_MAX_MPS 5.0f

typedef struct { /* what a walker's heel sounds like at 1 m */
    float tone_hz, tone_fade_s, tone_db;
    float rise_s, noise_fade_s, noise_db;
    SoundNoise noise;
} StepSound;

/* Levels in dB re 20 uPa, at the peak of a step, for soles of straw. TASTE, all of them, and
 * waiting for a person's ear: no measured steps by kind of ground were found, only 40 to 65 dB
 * quoted for steps indoors, without saying how it was measured. The tone is the thud of the ground
 * or the board under the heel; the noise is what crumbles, crunches or splashes.
 * It has to carry the step: small speakers play nothing below 200 Hz. */
/* clang-format off */
static const StepSound SOUND_OF[FOOTING_KINDS] = {
    [FOOTING_SOIL]     = {  72, 0.035f, 62, 0.002f, 0.030f, 67, {  300,  3000,  9000 } },
    [FOOTING_SAND]     = {  58, 0.030f, 54, 0.012f, 0.075f, 64, {  600,  5200, 20000 } },
    [FOOTING_WET_SAND] = {  78, 0.030f, 60, 0.006f, 0.050f, 65, {  300,  3000, 12000 } },
    [FOOTING_STONE]    = { 165, 0.012f, 62, 0.001f, 0.018f, 69, {  700,  6500, 48000 } },
    [FOOTING_PEBBLES]  = { 115, 0.016f, 57, 0.004f, 0.085f, 69, { 1500,  8500,   900 } },
    [FOOTING_WOOD]     = { 125, 0.055f, 68, 0.002f, 0.024f, 67, {  300,  3800, 48000 } },
    /* the tone of a bubble of 6 mm, 3.26 m/s over its radius (Minnaert) */
    [FOOTING_WATER]    = { 540, 0.028f, 60, 0.016f, 0.140f, 67, {  450,  5200,  2500 } },
};
static const StepSound SOUND_OF_GRASS =
                         {   0, 0.010f,  0, 0.012f, 0.070f, 64, { 1300,  6800,  2600 } };
/* clang-format on */

typedef struct { /* one contact of a foot with the ground */
    Vec3 at;
    Footing footing;
    float hardness; /* 1: as in the table */
} Tread;

static void hear_foot(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                      int32_t side, SoundStep *out);
static float landing_mps(const Footsteps *steps, const Sim *sim, int32_t side);
static Tread tread_at(const Sim *sim, PavedAt paved_at, Vec3 at, float hardness);
static float hardness_of(float mass_share, float speed_mps);
static void add_tread(Footsteps *steps, const Tread *tread, const Ears *ears, SoundStep *out);
static SoundStrike strike_of(Footsteps *steps, const StepSound *sound, float hardness);
static float varied(Footsteps *steps, float by);
static void hear_scraping(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                          SoundStep *out);
static float slides_mps(const Sim *sim, const HeroMotion *motion);
static float pascals(float level_db);

void footsteps_init(Footsteps *steps, const Sim *sim) {
    *steps = (Footsteps){ 0 };
    rng_seed(&steps->rng, hash_u32(sim_seed(sim) + 1));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        steps->is_down[side] = steps->is_flat[side] = true;
    }
}

void footsteps_hear(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                    SoundStep *out) {
    if (sim->hero_entity == SIM_NO_HERO) {
        return;
    }
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        hear_foot(steps, sim, paved_at, ears, side, out);
    }
    hear_scraping(steps, sim, paved_at, ears, out);
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    steps->falls_mps = hero->grounded ? 0 : fmaxf(-hero->vel.z, 0);
}

static void hear_foot(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                      int32_t side, SoundStep *out) {
    const Foot *foot = &sim->gait.foot[side];
    const Skeleton *body = &sim->gait.body;
    const bool lands = foot->planted && !steps->is_down[side];
    const bool is_flat = foot->planted && foot->pitch_rad <= FLAT_RAD;
    const bool rolls_flat = is_flat && !steps->is_flat[side];
    if (lands || rolls_flat) {
        const Vec3 at = lands ? foot->sole : body->joint[joint_of(JOINT_BALL, side)];
        const float mass_share = lands ? HEEL_MASS_SHARE : BALL_MASS_SHARE;
        const float speed_mps = landing_mps(steps, sim, side);
        const Tread tread = tread_at(sim, paved_at, at, hardness_of(mass_share, speed_mps));
        add_tread(steps, &tread, ears, out);
    }
    steps->is_down[side] = foot->planted;
    /* the heel comes up later in the same stance: that is no second landing */
    steps->is_flat[side] = foot->planted && (is_flat || (steps->is_flat[side] && !lands));
}

/* How fast her hip comes nearer to the foot that has just met the ground: the part of her speed
 * that the leg has to take up. Walking and running that is mostly her way forward over a leg that
 * slants, out of a jump it is her fall. The feet of the gait themselves come to the ground as
 * softly as they can, so their own speed says nothing. */
static float landing_mps(const Footsteps *steps, const Sim *sim, int32_t side) {
    const Skeleton *body = &sim->gait.body;
    const Vec3 leg =
        vec3_norm(vec3_sub(sim->gait.foot[side].sole, body->joint[joint_of(JOINT_HIP, side)]));
    const Vec3 goes = sim_hero_motion(sim).vel;
    return fmaxf(vec3_dot((Vec3){ goes.x, goes.y, -steps->falls_mps }, leg), SOFTEST_MPS);
}

static Tread tread_at(const Sim *sim, PavedAt paved_at, Vec3 at, float hardness) {
    Tread tread = { at, footing_of_hero(sim, at), hardness };
    if (paved_at && paved_at((Vec2){ at.x, at.y }, &tread.footing.kind)) {
        tread.footing.grass_m = 0;
    }
    return tread;
}

/* the push that stops the foot, against that of a walker's heel */
static float hardness_of(float mass_share, float speed_mps) {
    return mass_share * speed_mps / (HEEL_MASS_SHARE * TABLE_MPS);
}

static void add_tread(Footsteps *steps, const Tread *tread, const Ears *ears, SoundStep *out) {
    const float grass_m = tread->footing.grass_m;
    SoundStrike *ground = sound_step_add(out);
    if (ground) {
        *ground = strike_of(steps, &SOUND_OF[tread->footing.kind], tread->hardness);
        ground->noise_pa /= 1 + DULLER_PER_GRASS_M * grass_m;
        ears_place(ears, tread->at, ground);
    }
    SoundStrike *grass = grass_m > 0 ? sound_step_add(out) : NULL;
    if (grass) {
        *grass = strike_of(steps, &SOUND_OF_GRASS, tread->hardness);
        grass->noise_pa *= sqrtf(fminf(grass_m / GRASS_FULL_M, 1));
        ears_place(ears, tread->at, grass);
    }
}

static SoundStrike strike_of(Footsteps *steps, const StepSound *sound, float hardness) {
    const float shorter = powf(fmaxf(hardness, 0.01f), SHORTER_POWER);
    const float level = powf(hardness, RANGE_POWER) * varied(steps, VARIES_LEVEL);
    const float pitch = varied(steps, VARIES_PITCH);
    SoundNoise noise = sound->noise;
    noise.low_hz *= pitch;
    noise.high_hz *= pitch * shorter;
    return (SoundStrike){
        .rise_s = sound->rise_s / shorter,
        .tone_pa = sound->tone_db > 0 ? sqrtf(2) * level * pascals(sound->tone_db) : 0,
        .tone_hz = sound->tone_hz * varied(steps, VARIES_PITCH),
        .tone_fade_s = sound->tone_fade_s,
        .noise_pa = level * pascals(sound->noise_db),
        .noise_fade_s = sound->noise_fade_s * varied(steps, VARIES_FADE),
        .noise = noise,
    };
}

static float varied(Footsteps *steps, float by) {
    return 1 + rng_range(&steps->rng, -by, by);
}

/* Only where she is carried down a slope that does not hold her: braking and turning her feet stay
 * where the gait put them. A row of short scrapes that run into each other, each a little
 * different: a foot that slips catches and lets go. */
static void hear_scraping(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                          SoundStep *out) {
    const HeroMotion motion = sim_hero_motion(sim);
    const Foot *foot = sim->gait.foot;
    const float speed_mps = slides_mps(sim, &motion);
    steps->scrape_in_steps -= steps->scrape_in_steps > 0;
    if (steps->scrape_in_steps > 0 || speed_mps < SCRAPE_FROM_MPS ||
        !(foot[SIDE_LEFT].planted || foot[SIDE_RIGHT].planted)) {
        return;
    }
    const Vec3 at = foot[foot[SIDE_LEFT].planted ? SIDE_LEFT : SIDE_RIGHT].sole;
    steps->scrape_in_steps = SCRAPE_EVERY_STEPS;
    const Tread tread =
        tread_at(sim, paved_at, at, fminf(speed_mps, SCRAPE_MAX_MPS) / SCRAPE_TABLE_MPS);
    const int32_t first = out->strike_count;
    add_tread(steps, &tread, ears, out);
    for (int32_t i = first; i < out->strike_count; i++) {
        out->strikes[i].tone_pa = 0;
        out->strikes[i].rise_s = SCRAPE_RISE_S;
        out->strikes[i].noise_fade_s = SCRAPE_FADE_S;
    }
}

/* How fast she goes down a slope that is steeper than her feet hold, as in hero.c; else 0. The gait
 * never moves a foot that is down, so her body has to tell how fast it slides. */
static float slides_mps(const Sim *sim, const HeroMotion *motion) {
    const TerrainSample ground = terrain_sample(&sim->terrain, motion->pos.x, motion->pos.y);
    const Vec2 slope = { ground.slope_x, ground.slope_y };
    const float steep = vec2_len(slope);
    if (!motion->grounded || steep <= SURFACE_SHORT_GRASS.friction) {
        return 0;
    }
    return -vec2_dot((Vec2){ motion->vel.x, motion->vel.y }, slope) / steep;
}

static float pascals(float level_db) {
    return 20e-6f * powf(10, level_db / 20);
}
