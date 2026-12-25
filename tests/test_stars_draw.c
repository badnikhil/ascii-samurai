#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

#include "celestial.h"
#include "scene.h"
#include "sky_view.h"
#include "stars.h"
#include "stars_fixture.h"

#define TWINKLE_BEATS \
    64 /* as in stars.c: stars this far apart in the arrays are on the same beat */

static Drawn brightest(const Night *night);
static Drawn faintest(const Night *night);
static float brightness_swing(Night *night, float altitude_deg);

FIXTURE(Night, night_setup, night_teardown)

/* a star on the meridian, above the pole, moved up to the top row of the screen */
TEST_F(Night, star_fades_over_the_last_cell_before_the_edge) {
    const SkyFrame sky = sky_frame_of(&fixture->frame);
    float before = 1000;
    for (float row = 2; row > 0.1f; row -= 0.3f) {
        const float altitude_deg = 2 * atanf((sky.row - row) / 80) / RAD;
        const Drawn seen =
            draw(fixture, sky_of(0, 0, 125 - altitude_deg), (StarTime){ 0, 0, DARK });
        CHECK_INT(seen.count, 1);
        CHECK(row > 1.1f ? seen.cell.g > 200 : seen.cell.g < before);
        before = row > 1.1f ? 255 : seen.cell.g;
    }
    CHECK(before < 60);
}

TEST_F(Night, twinkling_is_slight_overhead_and_strong_near_the_horizon) {
    const float high = brightness_swing(fixture, 60), low = brightness_swing(fixture, 8);
    CHECK(high > 0.002f && high < 0.03f);
    CHECK(low > 0.08f && low < 0.35f);
}

/* low in the sky, where it swings most: never more than a tenth of full brightness in a frame */
TEST_F(Night, twinkling_has_no_jumps) {
    const Stars *star = sky_of(3, 180, 63);
    Drawn before = draw(fixture, star, (StarTime){ 0, 0, DARK });
    int32_t largest = 0;
    for (int32_t frame = 1; frame < 600; frame++) {
        const Drawn now = draw(fixture, star, (StarTime){ 0, frame / 60.0, DARK });
        const int32_t change = abs(now.cell.g - before.cell.g);
        largest = change > largest ? change : largest;
        before = now;
    }
    CHECK(largest > 0 && largest <= 25);
}

/* two equal stars, low in the sky: were they in step, the whole sky would pulse */
TEST_F(Night, each_star_twinkles_on_its_own) {
    Stars *stars = sky_of(3, 170, 63);
    stars->magnitude[TWINKLE_BEATS] = 3; /* the same beat, so only the number of the star differs */
    put_star(stars, TWINKLE_BEATS, 190, 63);
    int32_t apart = 0;
    for (int32_t look = 0; look < 40; look++) {
        const Drawn last = draw(fixture, stars, (StarTime){ 0, look / 4.0, DARK });
        CHECK_INT(last.count, 2);
        apart += abs(brightest(fixture).cell.g - last.cell.g) > 5;
    }
    CHECK(apart > 5);
}

/* not with the calendar, whatever its speed: 60 steps are a second */
TEST(twinkling_and_meteors_run_in_real_seconds) {
    SimClock clock;
    clock_init(&clock);
    clock_set_time_scale(&clock, 600);
    for (int32_t step = 0; step < 60; step++) {
        clock_step(&clock);
    }
    const SkyLight light = sky_light_at(&clock);
    CHECK_NEAR(star_time_at(&clock, &light).real_s, 1.0, 1e-9);
}

TEST_F(Night, star_is_drawn_in_its_own_colour) {
    Stars *stars = sky_of(2, 0, 90);
    stars->look[0] = cell_of('+', (Rgb){ 250, 200, 100 });
    const Cell seen = draw(fixture, stars, (StarTime){ 0, 0, DARK }).cell;
    CHECK(seen.r > 100);
    CHECK_NEAR(seen.g, seen.r * 0.8f, 2);
    CHECK_NEAR(seen.b, seen.r * 0.4f, 2);
}

/* in one place with more specks than its cell can hold */
TEST_F(Night, specks_never_take_the_place_of_a_star) {
    Stars *stars = sky_of(5, 0, 80);
    stars->look[0] = cell_of('*', (Rgb){ 255, 255, 255 });
    for (int32_t i = STARS_NAKED_EYE; i < STARS_NAKED_EYE + 6; i++) {
        stars->magnitude[i] = 5;
        put_star(stars, i, 0, 80);
    }
    CHECK_INT(draw(fixture, stars, (StarTime){ 0, 0, DARK }).count, SKY_PLACES);
    int32_t star_seen = 0;
    for (int32_t i = 0; i < fixture->out.sky.cols * fixture->out.sky.rows; i++) {
        star_seen += fixture->out.sky.cells[i].glyph == '*' - GLYPH_FIRST;
    }
    CHECK_INT(star_seen, 1);
}

/* the arrays are worked through in blocks of 256: the ends of one, of the stars and of the specks
 */
TEST_F(Night, last_star_of_every_block_is_drawn) {
    static const int32_t LAST[] = { 255, 511, STARS_NAKED_EYE - 1, STARS_TOTAL - 1 };
    for (int32_t i = 0; i < 4; i++) {
        Stars *stars = sky_of(3, 0, -80); /* its first star never rises */
        for (int32_t star = 0; star < STARS_TOTAL; star++) {
            stars->magnitude[star] = 3;
            put_star(stars, star, 0, -80);
        }
        put_star(stars, LAST[i], 0, 80);
        CHECK_INT(draw(fixture, stars, (StarTime){ 0, 0, DARK }).count, 1);
    }
}

/* a screen faster than 60 Hz asks between two steps */
TEST_F(Night, twinkling_goes_on_between_two_steps) {
    const Stars *star = sky_of(3, 180, 63);
    const Drawn whole_step_on = draw(fixture, star, (StarTime){ 0, 1.1 + 1 / 60.0, DARK });
    const Drawn at_step = draw(fixture, star, (StarTime){ 0, 1.1, DARK });
    fixture->frame.alpha = 1;
    const Drawn drawn_ahead = draw(fixture, star, (StarTime){ 0, 1.1, DARK });
    CHECK_INT(drawn_ahead.cell.g, whole_step_on.cell.g);
    CHECK(at_step.cell.g != whole_step_on.cell.g);
}

/* the same at the left and the right: a star on the horizon's height, one cell and a half in, then
 * less */
TEST_F(Night, star_fades_at_the_sides_too) {
    const SkyFrame sky = sky_frame_of(&fixture->frame);
    for (int32_t side = -1; side <= 1; side += 2) {
        int32_t level[2];
        for (int32_t i = 0; i < 2; i++) {
            const float cols_in = i == 0 ? 1.5f : 0.3f, x = (float)side * (sky.col - cols_in) / 160;
            const float z = 0.5f, square = x * x + z * z; /* stereographic, backwards */
            const Vec3 toward = { 2 * x / (1 + square), (1 - square) / (1 + square),
                                  2 * z / (1 + square) };
            Stars *stars = sky_of(0, 0, 0);
            const float sin_site = sinf(35 * RAD), cos_site = cosf(35 * RAD);
            stars->x[0] = cos_site * toward.z - sin_site * toward.y; /* at sidereal angle 0 */
            stars->y[0] = toward.x;
            stars->z[0] = sin_site * toward.z + cos_site * toward.y;
            const Drawn seen = draw(fixture, stars, (StarTime){ 0, 0, DARK });
            CHECK_INT(seen.count, 1);
            CHECK_NEAR(seen.col, sky.col + (float)side * (sky.col - cols_in), 0.2);
            level[i] = seen.cell.g;
        }
        CHECK(level[0] > 200);
        CHECK_NEAR(level[1], level[0] * 0.3f, 12);
    }
}

/* 20 seconds at 60 frames a second, far from the pole, where the sky moves fast, up and to the
 * left */
TEST_F(Night, star_glides_by_a_pixel_at_a_time_and_never_back) {
    const Stars *star = sky_of(1, 90, 30);
    Drawn before = draw(fixture, star, (StarTime){ 0.36, 0, DARK });
    CHECK_INT(before.count, 1);
    int32_t back = 0, jumps = 0, missing = 0;
    for (int32_t frame = 1; frame < 1200; frame++) {
        const double real_s = frame / 60.0;
        const double angle = 0.36 + real_s * 60 * CELESTIAL_TAU / SIDEREAL_DAY_S;
        const Drawn now = draw(fixture, star, (StarTime){ angle, real_s + 1000, DARK });
        missing += now.count != 1 || now.cell.glyph != before.cell.glyph;
        back += now.col > before.col + 0.01f || now.row > before.row + 0.01f;
        jumps += before.col - now.col > 0.17f || before.row - now.row > 0.09f;
        before = now;
    }
    CHECK_INT(missing, 0);
    CHECK_INT(back, 0);
    CHECK_INT(jumps, 0);
}

/* six minutes, one meteor in each three, looked at five times a second */
TEST_F(Night, meteor_falls_once_in_three_minutes_and_is_gone_within_a_second) {
    static Stars none;
    none = *sky_of(0, 0, -90); /* its one star never rises */
    int32_t meteors = 0, looks = 0, longest = 0, lasted = 0, odd_glyphs = 0;
    for (int32_t look = 0; look < 360 * 5; look++) {
        const Drawn seen = draw(fixture, &none, (StarTime){ 0, look / 5.0, DARK });
        const bool falling = seen.count > 0;
        meteors += falling && lasted == 0;
        lasted = falling ? lasted + 1 : 0;
        longest = lasted > longest ? lasted : longest;
        looks += falling;
        odd_glyphs += falling && !strchr("|/\\-", seen.cell.glyph + GLYPH_FIRST);
    }
    CHECK_INT(meteors, 2);
    CHECK_INT(odd_glyphs, 0);
    CHECK(looks >= 2 * 2);
    CHECK(longest <= 6); /* 0.8 s and the tail */
}

/* The head is the brightest glyph: it only goes down, the tail above it gets fainter upwards, and
 * the whole path is 15 to 30 degrees: 22 to 79 columns long on the screen, a row counted as two. */
TEST_F(Night, meteor_falls_head_first_with_a_fading_tail) {
    const Stars *none = sky_of(0, 0, -90);
    for (int32_t span = 0; span < 3; span++) {
        double from_s = span * 180.0;
        while (draw(fixture, none, (StarTime){ 0, from_s, DARK }).count == 0) {
            from_s += 0.2;
        }
        Drawn first = { 0 }, last = { 0 };
        int32_t climbs = 0, wrong_tail = 0, faded = 0;
        for (double real_s = from_s - 0.2; real_s < from_s + 1.3; real_s += 1 / 60.0) {
            if (draw(fixture, none, (StarTime){ 0, real_s, DARK }).count == 0) {
                continue;
            }
            const Drawn head = brightest(fixture);
            climbs += first.count > 0 && head.row < last.row - 1.1f; /* glyphs stand a row apart */
            const Drawn end = faintest(fixture);
            wrong_tail += end.row > head.row;
            faded += end.cell.g < head.cell.g / 4;
            first = first.count > 0 ? first : head;
            last = head;
        }
        const float length = hypotf(last.col - first.col, 2 * (last.row - first.row));
        CHECK_INT(climbs, 0);
        CHECK_INT(wrong_tail, 0);
        CHECK(faded > 5);
        CHECK(length > 19 && length < 80);
        CHECK(last.row > first.row + 1);
    }
}

TEST_F(Night, no_meteor_shows_in_a_bright_sky) {
    int32_t seen = 0;
    for (int32_t look = 0; look < 180 * 5; look++) {
        seen += draw(fixture, sky_of(0, 0, -90), (StarTime){ 0, look / 5.0, 0 }).count;
    }
    CHECK_INT(seen, 0);
}

TEST(keys_of_the_sky_scene_give_the_nights_they_name) {
    static Scene scene;
    const SceneConfig config = {
        .def = scene_find("sky"), .sim = { .seed = SEED }, .view = VIEW_SIDE, .cells_per_metre = 16
    };
    REQUIRE(scene_init(&scene, &config));
    static const struct {
        float sky_lux, moon_lux; /* dusk, midnight, full moon, winter */
        bool bright;
    } NIGHTS[SCENE_KEYS] = {
        { 6, 0, true }, { 0.001f, 0, false }, { 0.02f, 0.2f, false }, { 0.001f, 0, false }
    };
    for (int32_t key = 0; key < SCENE_KEYS; key++) {
        scene.def->on_key(&scene.sim, key);
        const SkyLight *light = sim_sky(&scene.sim);
        CHECK_REL(light->sky_lux, NIGHTS[key].sky_lux, NIGHTS[key].bright ? 0.9 : 0.3);
        CHECK_NEAR(light->moon_lux, NIGHTS[key].moon_lux, 0.05);
    }
    scene_shutdown(&scene);
}

/* also: a sky that is redrawn, not added to, and that stays where it is when the hero walks off */
TEST(scene_shows_the_stars_in_the_side_view_only) {
    static Scene scene;
    ViewOut out;
    const SceneConfig config = {
        .def = scene_find("sky"), .sim = { .seed = SEED }, .view = VIEW_SIDE, .cells_per_metre = 16
    };
    REQUIRE(scene_init(&scene, &config));
    if (CHECK(view_out_init(&out, COLS, ROWS))) {
        scene_start_at(&scene, NEW_MOON_DAY, 0);
        scene_draw(&scene, 1, &out);
        const uint32_t starry = grid_hash(&out.sky);
        scene.sim.world.ents[scene.marker].pos.x += 3.3f;
        camera_cut_to(&scene.camera, VIEW_SIDE, 8);
        scene_draw(&scene, 1, &out);
        CHECK_INT(grid_hash(&out.sky), starry);
        scene.view = VIEW_TOPDOWN;
        scene_draw(&scene, 1, &out);
        const uint32_t from_above = grid_hash(&out.sky);
        grid_clear(&out.sky);
        CHECK_INT(from_above, grid_hash(&out.sky));
        CHECK(from_above != starry);
        view_out_free(&out);
    }
    scene_shutdown(&scene);
}

/* of what draw left in the grid */
static Drawn brightest(const Night *night) {
    const Grid *sky = &night->out.sky;
    Drawn best = { 0 };
    for (int32_t i = 0; i < sky->cols * sky->rows; i++) {
        const uint8_t glyph = sky->cells[i].glyph;
        if (glyph != GLYPH_NONE && glyph != GLYPH_REACHED && sky->cells[i].g > best.cell.g) {
            best = glyph_in(sky, i);
        }
    }
    return best;
}

static Drawn faintest(const Night *night) {
    const Grid *sky = &night->out.sky;
    Drawn best = { .cell = { .g = 255 } };
    for (int32_t i = 0; i < sky->cols * sky->rows; i++) {
        const uint8_t glyph = sky->cells[i].glyph;
        if (glyph != GLYPH_NONE && glyph != GLYPH_REACHED && sky->cells[i].g < best.cell.g) {
            best = glyph_in(sky, i);
        }
    }
    return best;
}

/* half the way from the dimmest to the brightest over 10 s, as a part of the mean; the star
 * stands on the meridian above the pole */
static float brightness_swing(Night *night, float altitude_deg) {
    const bool above_pole = altitude_deg > 35;
    const Stars *star =
        sky_of(3, above_pole ? 0 : 180, above_pole ? 125 - altitude_deg : 55 + altitude_deg);
    float dimmest = 255, brightest = 0;
    for (int32_t frame = 0; frame < 100; frame++) {
        const Drawn seen = draw(night, star, (StarTime){ 0, frame / 10.0, DARK });
        dimmest = fminf(dimmest, seen.cell.g);
        brightest = fmaxf(brightest, seen.cell.g);
    }
    return (brightest - dimmest) / (brightest + dimmest);
}
