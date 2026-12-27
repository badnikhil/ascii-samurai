/* hearing_fixture: what the tests of hearing share: test_hearing.c, test_hearing_wind.c. */
#ifndef HEARING_FIXTURE_H
#define HEARING_FIXTURE_H
#include <math.h>

#include "grass_fixture.h"
#include "hearing.h"

#define SEED 7u
#define POSTS 65
#define START_M 20.0f
#define SCRAPE_FADE_S 0.045f
#define SECONDS(s) ((int32_t)((s) * SIM_HZ))

static const Vec2 EAST = { 1, 0 }, NORTH = { 0, 1 }, REST = { 0, 0 };

typedef struct {
    Sim sim; /* level bare ground, no wind, she stands on it */
    Hearing hearing;
    SoundStep heard; /* in the last step */
} Walk;

typedef struct { /* over some steps */
    int32_t sounds, landings;
    float loudest_pa, softest_pa; /* of a strike, its parts together, at 1 m */
    float brightest_hz;
    int32_t scrapes, scrapes_in_the_air; /* told by how they fade */
    float tone_hz;                       /* mean */
} StepsHeard;

static PavedAt paved; /* what `go` asks */

static inline bool walk_setup(Walk *fixture);
static inline void walk_teardown(Walk *fixture);
static inline void step(Walk *walk, Vec2 move, bool runs);
static inline StepsHeard go(Walk *walk, Vec2 move, bool runs, int32_t steps);
static inline StepsHeard go_by(Walk *walk, const Input *in);
static inline void sow_all(Grass *grass, uint8_t length_cm);

static inline bool walk_setup(Walk *fixture) {
    Sim *sim = &fixture->sim;
    if (!sim_init_with_terrain(sim, &(SimConfig){ .seed = SEED }, POSTS, POSTS)) {
        return false;
    }
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ 0 }, HERO_RADIUS_M, HERO_HEIGHT_M));
    sim_place_hero(sim, (Vec2){ START_M, START_M });
    wind_set_mean(&sim->wind, REST);
    hearing_init(&fixture->hearing, sim);
    return true;
}

static inline void walk_teardown(Walk *fixture) {
    sim_shutdown(&fixture->sim);
}

static inline void step(Walk *walk, Vec2 move, bool runs) {
    go(walk, move, runs, 1);
}

static inline StepsHeard go(Walk *walk, Vec2 move, bool runs, int32_t steps) {
    StepsHeard all = { .softest_pa = INFINITY };
    Input in = input_neutral();
    in.move = move;
    in.held[ACT_RUN] = runs;
    int32_t tones = 0;
    for (int32_t i = 0; i < steps; i++) {
        const StepsHeard one = go_by(walk, &in);
        all.landings += one.landings;
        all.scrapes += one.scrapes;
        all.scrapes_in_the_air += one.scrapes_in_the_air;
        tones += one.tone_hz > 0;
        all.tone_hz += one.tone_hz;
        all.sounds += one.sounds;
        all.loudest_pa = fmaxf(all.loudest_pa, one.loudest_pa);
        all.softest_pa = fminf(all.softest_pa, one.softest_pa);
        all.brightest_hz = fmaxf(all.brightest_hz, one.brightest_hz);
    }
    all.tone_hz /= tones > 0 ? (float)tones : 1;
    return all;
}

/* one step of the simulation */
static inline StepsHeard go_by(Walk *walk, const Input *in) {
    const Foot *foot = walk->sim.gait.foot;
    const bool was_down[SIDE_COUNT] = { foot[0].planted, foot[1].planted };
    sim_step(&walk->sim, in);
    hearing_step(&walk->hearing, &(HearingFrom){ &walk->sim, EAST, paved, NULL }, &walk->heard);
    StepsHeard heard = { .sounds = walk->heard.strike_count, .softest_pa = INFINITY };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        heard.landings += foot[side].planted && !was_down[side];
    }
    for (int32_t i = 0; i < walk->heard.strike_count; i++) {
        const SoundStrike *strike = &walk->heard.strikes[i];
        const float pa = strike->tone_pa + strike->noise_pa;
        heard.loudest_pa = fmaxf(heard.loudest_pa, pa);
        heard.softest_pa = fminf(heard.softest_pa, pa);
        heard.brightest_hz = fmaxf(heard.brightest_hz, strike->noise.high_hz);
        heard.tone_hz = strike->tone_pa > 0 ? strike->tone_hz : heard.tone_hz;
        const bool is_scrape = strike->noise_fade_s == SCRAPE_FADE_S;
        heard.scrapes += is_scrape;
        heard.scrapes_in_the_air += is_scrape && !foot[0].planted && !foot[1].planted;
    }
    return heard;
}

static inline void sow_all(Grass *grass, uint8_t length_cm) {
    plant_evenly(grass, length_cm, length_cm);
    grass->is_sown = true;
    grass_fields_changed(grass);
}
#endif
