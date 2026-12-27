#include "footsteps.h"

#include "physics_constants.h"
#include "struck.h"

/* The part of her mass that stops with the foot when the heel comes down first, and when the ball
 * does: 6.8 and 1.7 % (Lieberman et al. 2010, Nature 463:531). A runner's foot that lands flat gets
 * that of the heel: an assumption, it is somewhere between the two. */
#define HEEL_MASS_SHARE 0.068f
#define BALL_MASS_SHARE 0.017f
/* the levels of the table hold for a heel that is landed on this fast: a walk's */
#define TABLE_MPS 0.5f
/* a foot that is only put down, with no way on her, still takes her weight; an assumption */
#define SOFTEST_MPS 0.2f
/* whoever walks or runs comes down with this share of his speed, from the leg he sets ahead */
#define MEN_COME_DOWN 0.28f
#define HER_KG 54.0f
#define FLAT_RAD 0.01f
/* Snow under a sole: near freezing the grains slide over each other on films of water, a dull
 * crunch. From some degrees below they break and stick and slip instead: it creaks, and the
 * colder, the higher. TASTE, all of these numbers. */
#define CREAKS_BELOW_C -1.0f
#define CREAKS_FULL_C -8.0f
#define CREAK_DB 57
#define CREAK_HZ 420.0f
#define CREAK_COLD_HZ 780.0f
#define CREAK_S 0.11f
#define CREAK_FALLS 0.72f /* its pitch, while the weight goes on */
#define DULLER_PER_GRASS_M 8.0f /* grass between the sole and the ground */
#define GRASS_FULL_M 0.4f       /* more under a sole sounds no louder */
/* scraping */
#define SCRAPE_EVERY_STEPS 2
#define SCRAPE_RISE_S 0.02f
#define SCRAPE_FADE_S 0.045f
#define SCRAPE_FROM_MPS 0.3f
#define SCRAPE_TABLE_MPS 2.0f /* the levels of the table hold for a foot that slides this fast */
#define SCRAPE_MAX_MPS 5.0f

/* What a walker's heel sounds like, at the peak of the step, for soles of straw. TASTE, all of
 * them, and waiting for a person's ear: no measured steps by kind of ground were found, only 40 to
 * 65 dB quoted for steps indoors, without saying how it was measured. The tone is the thud of the
 * ground or the board under the heel; the noise is what crumbles, crunches or splashes. It has to
 * carry the step: small speakers play nothing below 200 Hz. */
/* clang-format off */
static const StruckSound SOUND_OF[FOOTING_KINDS] = {
    [FOOTING_SOIL]     = {  72, 0.035f, 62, 0.002f, 0.030f, 67, {  300,  3000,  9000 } },
    [FOOTING_SAND]     = {  58, 0.030f, 54, 0.012f, 0.075f, 64, {  600,  5200, 20000 } },
    [FOOTING_WET_SAND] = {  78, 0.030f, 60, 0.006f, 0.050f, 65, {  300,  3000, 12000 } },
    [FOOTING_STONE]    = { 165, 0.012f, 62, 0.001f, 0.018f, 69, {  700,  6500, 48000 } },
    [FOOTING_PEBBLES]  = { 115, 0.016f, 57, 0.004f, 0.085f, 69, { 1500,  8500,   900 } },
    [FOOTING_WOOD]     = { 125, 0.055f, 68, 0.002f, 0.024f, 67, {  300,  3800, 48000 } },
    /* the tone of a bubble of 6 mm, 3.26 m/s over its radius (Minnaert) */
    [FOOTING_WATER]    = { 540, 0.028f, 60, 0.016f, 0.140f, 67, {  450,  5200,  2500 } },
    [FOOTING_SNOW]     = {  70, 0.030f, 52, 0.030f, 0.110f, 62, {  350,  3400,  1100 } },
};
static const StruckSound SOUND_OF_GRASS =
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
static void add_creak(Footsteps *steps, const Tread *tread, float temp_c, const Ears *ears,
                      SoundStep *out);
static void hear_men(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                     SoundStep *out);
static void hear_scraping(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                          SoundStep *out);
static float slides_mps(const Sim *sim, const HeroMotion *motion);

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
    if (sim->duel.runs) {
        hear_men(steps, sim, paved_at, ears, out);
    }
    hear_scraping(steps, sim, paved_at, ears, out);
    const Entity *hero = &sim->world.ents[sim->hero_entity];
    steps->falls_mps = hero->grounded ? 0 : fmaxf(-hero->vel.z, 0);
}

/* Their feet are those of the fight: a sole that is down as a whole, the heavier the louder. */
static void hear_men(Footsteps *steps, const Sim *sim, PavedAt paved_at, const Ears *ears,
                     SoundStep *out) {
    for (int32_t i = 0; i < sim->duel.fight.count; i++) {
        const Fighter *man = &sim->duel.fight.all[i];
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            const bool is_down = fight_foot_stands(&man->foot[side]);
            if (is_down && !steps->man_is_down[i][side] && man->phase != PHASE_FALLS &&
                !man->make.legend) {
                const float goes = hypotf(man->hips_mps.x, man->hips_mps.y);
                const float mass = HEEL_MASS_SHARE * man->make.body_kg / HER_KG;
                const Tread tread = tread_at(sim, paved_at, man->foot[side].to,
                                             hardness_of(mass, SOFTEST_MPS + MEN_COME_DOWN * goes));
                add_tread(steps, &tread, ears, out);
            }
            steps->man_is_down[i][side] = is_down;
        }
    }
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
        if (lands && tread.footing.kind == FOOTING_SNOW) {
            add_creak(steps, &tread, sim->atmosphere.temp_c, ears, out);
        }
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
    return (Tread){ at, footing_of_hero(sim, paved_at, at), hardness };
}

/* the push that stops the foot, against that of a walker's heel */
static float hardness_of(float mass_share, float speed_mps) {
    return mass_share * speed_mps / (HEEL_MASS_SHARE * TABLE_MPS);
}

static void add_tread(Footsteps *steps, const Tread *tread, const Ears *ears, SoundStep *out) {
    const float grass_m = tread->footing.grass_m;
    SoundStrike *ground = sound_step_add(out);
    if (ground) {
        *ground = struck(&steps->rng, &SOUND_OF[tread->footing.kind], tread->hardness);
        ground->noise_pa /= 1 + DULLER_PER_GRASS_M * grass_m;
        ears_place(ears, tread->at, ground);
    }
    SoundStrike *grass = grass_m > 0 ? sound_step_add(out) : NULL;
    if (grass) {
        *grass = struck(&steps->rng, &SOUND_OF_GRASS, tread->hardness);
        grass->noise_pa *= sqrtf(fminf(grass_m / GRASS_FULL_M, 1));
        ears_place(ears, tread->at, grass);
    }
}

static void add_creak(Footsteps *steps, const Tread *tread, float temp_c, const Ears *ears,
                      SoundStep *out) {
    const float cold = clampf((temp_c - CREAKS_BELOW_C) / (CREAKS_FULL_C - CREAKS_BELOW_C), 0, 1);
    SoundStrike *creak = cold > 0 ? sound_step_add(out) : NULL;
    if (creak) {
        const float hz =
            lerpf(CREAK_HZ, CREAK_COLD_HZ, cold) * struck_varied(&steps->rng, 0.12f);
        *creak = (SoundStrike){ .delay_s = 0.02f,
                                .rise_s = 0.03f,
                                .tone_pa = cold * struck_pascals(CREAK_DB) *
                                           struck_varied(&steps->rng, 0.3f),
                                .tone_hz = hz,
                                .tone_to_hz = CREAK_FALLS * hz,
                                .hold_s = CREAK_S,
                                .tone_fade_s = 0.02f };
        ears_place(ears, tread->at, creak);
    }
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
    const Vec2 slope = hero_slope_under(&sim->terrain, motion->pos);
    const float steep = vec2_len(slope);
    if (!motion->grounded || steep <= SURFACE_SHORT_GRASS.friction) {
        return 0;
    }
    return -vec2_dot((Vec2){ motion->vel.x, motion->vel.y }, slope) / steep;
}
