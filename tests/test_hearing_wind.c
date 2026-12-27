#include <math.h>

#include "check.h"

#include "hearing_fixture.h"

static float wind_pa(const Walk *walk);
static float mean_wind_pa(Walk *walk, float mps);
static float mean_rustle_pa(Walk *walk, Vec2 move, int32_t steps);

FIXTURE(Walk, walk_setup, walk_teardown)

/* her ears are at 0.68 of the wind at 10 m; the pressure goes with the speed to the 2.27, above 6
 * m/s to the 0.68 */
TEST_F(Walk, wind_is_louder_the_harder_it_blows) {
    const float breeze = mean_wind_pa(fixture, 5), gale = mean_wind_pa(fixture, 15);
    const float air = mean_wind_pa(fixture, 2.5f);
    CHECK_REL(breeze / air, powf(2, 2.27f), 0.35); /* gusts are not the same twice */
    CHECK_REL(gale / breeze, powf(1.8f, 2.27f) * powf(1.7f, 0.68f), 0.35);
}

/* or the limiter would bend it, and her steps with it */
TEST_F(Walk, storm_leaves_room_for_her_steps) {
    mean_wind_pa(fixture, 25);
    const SoundSides pa = fixture->heard.bed[SOUND_BED_WIND].pa;
    CHECK(fmaxf(pa.left, pa.right) < 0.4f * 0.15f); /* of a full sample */
}

TEST_F(Walk, wind_sounds_higher_the_harder_it_blows) {
    mean_wind_pa(fixture, 3);
    const float breeze_hz = fixture->heard.bed[SOUND_BED_WIND].noise.high_hz;
    mean_wind_pa(fixture, 15);
    CHECK(fixture->heard.bed[SOUND_BED_WIND].noise.high_hz > 2 * breeze_hz);
}

TEST_F(Walk, runner_hears_the_calm_air_she_runs_through) {
    step(fixture, REST, false);
    const float standing = wind_pa(fixture);
    go(fixture, EAST, true, SECONDS(4));
    CHECK(wind_pa(fixture) > 3 * standing);
}

TEST_F(Walk, air_is_heard_a_little_when_none_passes_her) {
    step(fixture, REST, false);
    CHECK_NEAR(wind_pa(fixture), 0.0006f, 0.0001); /* 30 dB */
}

/* the ear behind the head, seen from the wind, is the loud one */
TEST_F(Walk, wind_across_the_screen_is_louder_in_the_lee) {
    wind_set_mean(&fixture->sim.wind, (Vec2){ 8, 0 }); /* to the right */
    step(fixture, REST, false);
    const SoundSides pa = fixture->heard.bed[SOUND_BED_WIND].pa;
    CHECK(pa.right > 1.5f * pa.left);
}

TEST_F(Walk, grass_rustles_when_it_moves_and_only_then) {
    CHECK_NEAR(mean_rustle_pa(fixture, REST, 1), 0, 0.0); /* bare */
    sow_all(&fixture->sim.grass, 60);
    go(fixture, REST, false, SECONDS(4));
    const float calm = mean_rustle_pa(fixture, REST, SECONDS(1));
    const float legs = mean_rustle_pa(fixture, EAST, SECONDS(3));
    CHECK(legs > 20 * calm);
    go(fixture, REST, false, SECONDS(4));
    wind_set_mean(&fixture->sim.wind, (Vec2){ 4, 0 });
    const float breeze = mean_rustle_pa(fixture, REST, SECONDS(5));
    wind_set_mean(&fixture->sim.wind, (Vec2){ 9, 0 });
    CHECK(breeze > 5 * calm);
    CHECK(mean_rustle_pa(fixture, REST, SECONDS(5)) > 1.5f * breeze);
}

TEST_F(Walk, grass_on_the_right_rustles_on_the_right) {
    Grass *grass = &fixture->sim.grass;
    sow_all(grass, 60);
    for (int32_t iy = 0; iy < grass->grid->rows; iy++) {
        for (int32_t ix = 0; ix < grass->grid->cols; ix++) {
            if (ground_cell_centre((GroundCell){ ix, iy }).x < START_M + 1) {
                grass->cover[ground_index(grass->grid, ix, iy)] = 0;
            }
        }
    }
    wind_set_mean(&fixture->sim.wind, (Vec2){ 6, 0 });
    go(fixture, REST, false, SECONDS(1));
    const SoundSides pa = fixture->heard.bed[SOUND_BED_GRASS].pa;
    CHECK(pa.right > 1.5f * pa.left);
}

static float wind_pa(const Walk *walk) {
    const SoundSides pa = walk->heard.bed[SOUND_BED_WIND].pa;
    return 0.5f * (pa.left + pa.right);
}

static float mean_wind_pa(Walk *walk, float mps) {
    float sum = 0;
    wind_set_mean(&walk->sim.wind, vec2_scale(NORTH, mps));
    for (int32_t i = 0; i < SECONDS(8); i++) {
        step(walk, REST, false);
        sum += wind_pa(walk);
    }
    return sum / (float)SECONDS(8);
}

static float mean_rustle_pa(Walk *walk, Vec2 move, int32_t steps) {
    float sum = 0;
    for (int32_t i = 0; i < steps; i++) {
        step(walk, move, false);
        sum += walk->heard.bed[SOUND_BED_GRASS].pa.left;
    }
    return sum / (float)steps;
}
