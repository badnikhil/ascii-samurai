/* insects: who sings when, how fast, and who falls silent. */
#include "check.h"

#include "insects.h"
#include "nature_fixture.h"

#define NIGHT 23
#define NOON 12
#define LATE_SUMMER 230

typedef struct {
    int32_t chirps, near_chirps; /* within 8 m */
    float mean_hz, far_bed, cicada_bed;
} InsectsHeard;

FIXTURE(Outdoors, outdoors_setup, outdoors_teardown)

static InsectsHeard listen(Insects *insects, Outdoors *o, int32_t seconds) {
    InsectsHeard heard = { 0 };
    for (int32_t i = 0; i < SECONDS(seconds); i++) {
        SoundStep step = { 0 };
        o->sim.clock.step++;
        insects_hear(insects, &o->sim, &o->ears, &step);
        for (int32_t k = 0; k < step.strike_count; k++) {
            const SoundSides gain = step.strikes[k].gain;
            const float far_m = sqrtf(2 / (gain.left * gain.left + gain.right * gain.right));
            heard.chirps++;
            heard.near_chirps += far_m < 8;
            heard.mean_hz += step.strikes[k].tone_hz;
        }
        heard.far_bed = power_of(&step.bed[SOUND_BED_CRICKETS]);
        heard.cicada_bed = power_of(&step.bed[SOUND_BED_CICADAS]);
    }
    heard.mean_hz /= fmaxf((float)heard.chirps, 1);
    return heard;
}

static InsectsHeard at(Outdoors *o, int32_t day, float hour) {
    Insects insects;
    insects_init(&insects, 9);
    outdoors_at(o, day, hour);
    o->sim.clock.step = 0; /* the same crickets rest */
    return listen(&insects, o, 60);
}

/* 50 F: 40 chirps; 70 F: 120; 80 F: 160 (T = 50 + (N - 40) / 4) */
TEST(chirps_follow_the_law_of_dolbear) {
    CHECK_NEAR(insects_chirps_per_min(10), 40, 0.1);
    CHECK_NEAR(insects_chirps_per_min(21.111f), 120, 0.1);
    CHECK_NEAR(insects_chirps_per_min(26.667f), 160, 0.1);
    CHECK_NEAR(insects_chirps_per_min(-5), 0, 0.0);
}

TEST_F(Outdoors, crickets_sing_faster_and_higher_in_a_warmer_night) {
    fixture->sim.atmosphere.temp_c = 18; /* 97.6 a minute */
    const InsectsHeard cool = at(fixture, LATE_SUMMER, NIGHT);
    fixture->sim.atmosphere.temp_c = 27; /* 162.4 */
    const InsectsHeard warm = at(fixture, LATE_SUMMER, NIGHT);
    CHECK(cool.chirps > 100);
    CHECK_REL((float)warm.chirps / (float)cool.chirps, 162.4 / 97.6, 0.06);
    CHECK(warm.mean_hz > 1.05f * cool.mean_hz);
}

TEST_F(Outdoors, crickets_sing_by_night_and_cicadas_by_day) {
    fixture->sim.atmosphere.temp_c = 28;
    const InsectsHeard night = at(fixture, LATE_SUMMER, NIGHT),
                       day = at(fixture, LATE_SUMMER, NOON);
    CHECK(night.chirps > 100 && night.far_bed > 0);
    CHECK_NEAR(night.cicada_bed, 0, 0.0);
    CHECK_INT(day.chirps, 0);
    CHECK_NEAR(day.far_bed, 0, 0.0);
    CHECK(day.cicada_bed > 0);
}

TEST_F(Outdoors, season_makes_them_many_or_none) {
    const int32_t june = at(fixture, 172, NIGHT).chirps;
    const int32_t august = at(fixture, LATE_SUMMER, NIGHT).chirps;
    CHECK(june > 0);
    CHECK(august > june);
    CHECK_INT(at(fixture, 15, NIGHT).chirps, 0); /* January, though it is as warm */
    fixture->sim.atmosphere.temp_c = 28;
    CHECK_NEAR(at(fixture, 150, NOON).cicada_bed, 0, 0.0);
}

TEST_F(Outdoors, cold_rain_and_storm_silence_them) {
    Sim *sim = &fixture->sim;
    sim->atmosphere.temp_c = 11;
    CHECK_INT(at(fixture, LATE_SUMMER, NIGHT).chirps, 0);
    sim->atmosphere.temp_c = 22;
    CHECK(at(fixture, LATE_SUMMER, NIGHT).chirps > 0);
    sim->atmosphere.rain_rate_mm_h = 0.5f; /* a drizzle is enough */
    CHECK_INT(at(fixture, LATE_SUMMER, NIGHT).chirps, 0);
    CHECK_NEAR(at(fixture, LATE_SUMMER, NIGHT).far_bed, 0, 0.0);
    sim->atmosphere.temp_c = 31;
    CHECK_NEAR(at(fixture, 215, NOON).cicada_bed, 0, 0.0);
    sim->atmosphere.temp_c = 22;
    sim->atmosphere.rain_rate_mm_h = 0;
    wind_set_mean(&sim->wind, (Vec2){ 12, 0 });
    CHECK_INT(at(fixture, LATE_SUMMER, NIGHT).chirps, 0);
    CHECK_NEAR(at(fixture, LATE_SUMMER, NIGHT).far_bed, 0, 0.0);
}

TEST_F(Outdoors, crickets_near_a_runner_fall_silent_and_begin_again) {
    Insects insects;
    insects_init(&insects, 9);
    outdoors_at(fixture, LATE_SUMMER, NIGHT);
    Entity *hero = &fixture->sim.world.ents[fixture->sim.hero_entity];
    int32_t before = 0;
    for (fixture->ears.at.x = 30; before < 30 && fixture->ears.at.x < 100;
         fixture->ears.at.x += 6) {
        before = listen(&insects, fixture, 60).near_chirps; /* where does one sing near by? */
    }
    fixture->ears.at.x -= 6;
    CHECK(before >= 30);
    hero->vel = (Vec3){ 5, 0, 0 };
    const InsectsHeard run = listen(&insects, fixture, 60);
    CHECK_INT(run.near_chirps, 0);
    CHECK(run.chirps > 50); /* the others do not mind */
    hero->vel = (Vec3){ 0 };
    listen(&insects, fixture, 12);
    CHECK(listen(&insects, fixture, 60).near_chirps > before / 2);
}

TEST_F(Outdoors, crickets_live_in_grass_only) {
    fixture->sim.grass.is_sown = false;
    const InsectsHeard bare = at(fixture, LATE_SUMMER, NIGHT);
    CHECK_INT(bare.chirps, 0);
    CHECK_NEAR(bare.far_bed, 0, 0.0);
}

TEST_F(Outdoors, crickets_are_heard_from_where_the_grass_is_and_no_chirp_is_quite_the_last_one) {
    Grass *grass = &fixture->sim.grass;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        const float x = ((float)(i % grass->grid->cols + grass->grid->origin_ix)) * GROUND_CELL_M;
        if (x < OUTDOORS_MIDDLE_M + 2) {
            grass_make_bare(grass, i);
        }
    }
    outdoors_at(fixture, LATE_SUMMER, NIGHT);
    Insects insects;
    insects_init(&insects, 9);
    int32_t chirps = 0, like_before = 0;
    float before_pa = 0;
    for (int32_t i = 0; i < SECONDS(30); i++) {
        SoundStep step = { 0 };
        insects_hear(&insects, &fixture->sim, &fixture->ears, &step);
        for (int32_t k = 0; k < step.strike_count; k++) {
            const SoundStrike *chirp = &step.strikes[k];
            CHECK(chirp->gain.right > chirp->gain.left);
            CHECK(chirp->repeats >= 4 && chirp->is_choir);
            like_before += chirp->tone_pa == before_pa;
            before_pa = chirp->tone_pa;
            chirps++;
        }
    }
    CHECK(chirps > 30);
    CHECK_INT(like_before, 0);
}
