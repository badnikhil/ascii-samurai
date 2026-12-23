#include "check.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "celestial.h"
#include "fnv.h"
#include "scene.h"
#include "sky_view.h"
#include "stars.h"

#define SEED 7u
#define COLS 320
#define ROWS 90
#define RAD ((float)CELESTIAL_RAD_PER_DEG)
#define NEW_MOON_DAY 172
#define FULL_MOON_DAY 187
#define DARK 6.3f
#define NEVER_SEEN 99.0f
#define TWINKLE_BEATS \
    64 /* as in stars.c: stars this far apart in the arrays are on the same beat */
#define SIDEREAL_DAY_S 86164.1 /* measured against the real sky */

typedef struct { /* a sky and the grid it is drawn into */
    ViewOut out;
    ViewFrame frame;
} Night;

typedef struct { /* what stands on the screen */
    int32_t count;
    float col, row; /* of the last one, to a pixel */
    Cell cell;
} Drawn;

static bool night_setup(Night *fixture);
static void night_teardown(Night *fixture);
static const Stars *invented_sky(void);
static Stars *sky_of(float magnitude, float right_ascension_deg, float declination_deg);
static Drawn draw(Night *night, const Stars *stars, StarTime time);
static Drawn glyph_in(const Grid *sky, int32_t i);
static Drawn brightest(const Night *night);
static Drawn faintest(const Night *night);
static void put_star(Stars *stars, int32_t i, float right_ascension_deg, float declination_deg);
static Drawn draw_at(Night *night, int32_t day, float hour);
static StarTime time_of(int32_t day, double day_s);
static int32_t brighter_than(const Stars *stars, float magnitude);
static float brightness_swing(Night *night, float altitude_deg);

FIXTURE(Night, night_setup, night_teardown)

/* counted in the Bright Star Catalogue (Yale, 5th edition), which misses some of the last ones */
TEST(as_many_stars_of_each_brightness_as_in_the_real_sky) {
    const Stars *stars = invented_sky();
    CHECK_NEAR(brighter_than(stars, 1.5f), 22, 1);
    CHECK_REL(brighter_than(stars, 2.0f), 48, 0.1);
    CHECK_REL(brighter_than(stars, 2.5f), 92, 0.1);
    CHECK_REL(brighter_than(stars, 3.5f), 285, 0.1);
    CHECK_REL(brighter_than(stars, 4.5f), 892, 0.1);
    CHECK_REL(brighter_than(stars, 5.0f), 1604, 0.1);
    CHECK_REL(brighter_than(stars, 5.5f), 2847, 0.1);
    CHECK_REL(brighter_than(stars, 6.5f), 8355, 0.1);
}

TEST(stars_come_brightest_first_and_so_do_the_specks) {
    const Stars *stars = invented_sky();
    int32_t out_of_order = 0;
    for (int32_t i = 1; i < STARS_TOTAL; i++) {
        out_of_order += i != STARS_NAKED_EYE && stars->magnitude[i] < stars->magnitude[i - 1];
    }
    CHECK_INT(out_of_order, 0);
}

TEST(every_direction_is_a_unit_vector) {
    const Stars *stars = invented_sky();
    float worst = 0;
    for (int32_t i = 0; i < STARS_TOTAL; i++) {
        const float square =
            stars->x[i] * stars->x[i] + stars->y[i] * stars->y[i] + stars->z[i] * stars->z[i];
        worst = fmaxf(worst, fabsf(square - 1));
    }
    CHECK(worst < 1e-5f);
}

/* The pole of the Milky Way is at right ascension 192.86, declination 27.13 degrees. In the
 * catalogue 16 % of the stars are within a tenth of it (in sin b), 7 % in the last tenth. */
TEST(stars_crowd_towards_the_milky_way_as_the_real_ones_do) {
    const Stars *stars = invented_sky();
    const Vec3 pole = { cosf(27.13f * RAD) * cosf(192.86f * RAD),
                        cosf(27.13f * RAD) * sinf(192.86f * RAD), sinf(27.13f * RAD) };
    int32_t in_plane = 0, at_poles = 0, specks_near = 0;
    for (int32_t i = 0; i < STARS_TOTAL; i++) {
        const float sin_b =
            fabsf(stars->x[i] * pole.x + stars->y[i] * pole.y + stars->z[i] * pole.z);
        in_plane += i < STARS_NAKED_EYE && sin_b < 0.1f;
        at_poles += i < STARS_NAKED_EYE && sin_b > 0.9f;
        specks_near += i >= STARS_NAKED_EYE && sin_b < 0.25f;
    }
    CHECK_REL(in_plane, 0.16f * STARS_NAKED_EYE, 0.1);
    CHECK_REL(at_poles, 0.07f * STARS_NAKED_EYE, 0.15);
    CHECK(specks_near > 0.9f * STARS_SPECKS);
}

/* A square of 0.018 rad holds one speck and a circle that wide touches at most four of them; more
 * in one place would have no cell to stand in. */
TEST(specks_keep_apart) {
    const Stars *stars = invented_sky();
    const float near_cos = cosf(0.009f);
    int32_t worst = 0;
    for (int32_t i = STARS_NAKED_EYE; i < STARS_TOTAL; i++) {
        int32_t together = 0;
        for (int32_t k = STARS_NAKED_EYE; k < STARS_TOTAL; k++) {
            together +=
                stars->x[i] * stars->x[k] + stars->y[i] * stars->y[k] + stars->z[i] * stars->z[k] >
                near_cos;
        }
        worst = together > worst ? together : worst;
    }
    CHECK(worst <= 4);
}

TEST(only_bright_stars_are_tinted_and_some_are_blue_and_some_orange) {
    const Stars *stars = invented_sky();
    int32_t blue = 0, orange = 0, faint_tinted = 0;
    for (int32_t i = 0; i < STARS_NAKED_EYE; i++) {
        const Cell look = stars->look[i];
        const bool bright = stars->magnitude[i] < 2.5f;
        blue += bright && look.r < 240;
        orange += bright && look.b < 220;
        faint_tinted += stars->magnitude[i] > 4.6f && (look.r != 255 || look.b != 255);
    }
    CHECK(blue > 15 && blue < 60);
    CHECK(orange > 15 && orange < 60);
    CHECK_INT(faint_tinted, 0);
}

TEST(seed_alone_makes_the_sky) {
    static Stars again, other;
    stars_init(&again, SEED);
    stars_init(&other, SEED + 1);
    CHECK_INT(memcmp(&again, invented_sky(), sizeof again), 0);
    CHECK(other.x[0] != again.x[0]);
    CHECK_GOLDEN("sky_of_seed_7", fnv1a_bytes(FNV1A_OFFSET_BASIS, &again, sizeof again));
}

/* the figures of modules that turn sky brightness into the faintest star, and the task's */
TEST(faintest_star_follows_the_light_of_the_sky) {
    CHECK_NEAR(stars_limiting_magnitude(0.001f), 6.3, 0.1);  /* no moon */
    CHECK_NEAR(stars_limiting_magnitude(0.02f), 4.0, 0.15);  /* full moon */
    CHECK_NEAR(stars_limiting_magnitude(3.41f), -1.2, 0.15); /* the end of civil twilight */
    CHECK(stars_limiting_magnitude(15000) < -9);
}

/* half covered: ((1 - 0.5^2 - 0.2) / 0.8)^2 = 0.47 of a star is seen, 0.81 magnitudes less */
TEST(clouds_dim_the_stars_and_a_covered_sky_has_none) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, 172, 0);
    const SkyLight clear = sky_light_at(&clock);
    const SkyLight half = sky_light_under_clouds(&clear, 0.5f);
    const SkyLight covered = sky_light_under_clouds(&clear, 1);
    const float limit = star_time_at(&clock, &clear).limiting_magnitude;
    const float behind_none = stars_limiting_magnitude(half.sky_lux);
    CHECK_NEAR(star_time_at(&clock, &half).limiting_magnitude, behind_none - 0.814f, 0.01);
    CHECK(limit > 6);
    CHECK(star_time_at(&clock, &covered).limiting_magnitude < -5);
}

/* 35 degrees up is tan(17.5) of the half width */
TEST_F(Night, pole_star_stands_still_35_degrees_up) {
    const Stars *pole = sky_of(0, 0, 90);
    for (double hour = 0; hour < 24; hour += 5) {
        const Drawn seen = draw(fixture, pole, (StarTime){ hour * CELESTIAL_TAU / 24, 0, DARK });
        CHECK_INT(seen.count, 1);
        CHECK_NEAR(seen.col, 160, 0.17);
        CHECK_NEAR(seen.row, 65 - 80 * tanf(17.5f * RAD), 0.1);
    }
}

/* against the exact spherical trigonometry the sun and the moon are placed with */
TEST_F(Night, star_is_where_its_declination_and_hour_angle_say) {
    const SkyFrame sky = sky_frame_of(&fixture->frame);
    for (float declination = 10; declination < 90; declination += 23) {
        const Stars *star = sky_of(0, 100, declination);
        for (float turned = 0; turned < 360; turned += 31) {
            const Vec3 toward = celestial_direction(
                (double)(declination * RAD), (double)((turned - 100) * RAD), SITE_LATITUDE_RAD);
            const ScreenPos at = sky_project(sky, toward, 0);
            const bool on_screen = toward.z > 0.1f && at.row > 0 && at.col > 0 && at.col < COLS;
            const Drawn seen = draw(fixture, star, (StarTime){ (double)(turned * RAD), 0, DARK });
            if (on_screen) {
                CHECK_INT(seen.count, 1);
                CHECK_NEAR(seen.col, at.col, 0.17);
                CHECK_NEAR(seen.row, at.row, 0.09);
            }
            if (toward.z < 0) {
                CHECK_INT(seen.count, 0);
            }
        }
    }
}

/* From above the pole at midnight to beside it six sidereal hours later: seen from the north the
 * sky turns against the clock, so what was at the top is at the left. */
TEST_F(Night, quarter_turn_takes_six_hours_and_goes_against_the_clock) {
    const StarTime midnight = time_of(NEW_MOON_DAY, 0);
    const StarTime later = time_of(NEW_MOON_DAY, SIDEREAL_DAY_S / 4);
    CHECK_NEAR(later.sidereal_angle_rad - midnight.sidereal_angle_rad, CELESTIAL_TAU / 4, 0.001);
    const float overhead_deg = (float)(midnight.sidereal_angle_rad / CELESTIAL_RAD_PER_DEG);
    const Stars *star = sky_of(0, fmodf(overhead_deg, 360), 70);
    const StarTime dark = { midnight.sidereal_angle_rad, 0, DARK };
    const StarTime dark_later = { later.sidereal_angle_rad, 0, DARK };
    const Drawn top = draw(fixture, star, dark), left = draw(fixture, star, dark_later);
    CHECK_NEAR(top.col, 160, 0.17);
    CHECK_NEAR(top.row, 65 - 80 * tanf(27.5f * RAD), 0.1); /* 55 degrees up */
    CHECK(left.col < 130);
    CHECK_NEAR(left.row, 65 - 80 * tanf(17.5f * RAD), 5);
}

/* The clock keeps the sun due south at noon, which the real sun is only on average: a day of the
 * stars can be 30 s off, a year is exact: 366 turns in 365 days. */
TEST(stars_turn_once_in_a_sidereal_day) {
    double worst = 0;
    for (int32_t day = 1; day <= 365; day += 13) {
        const double turned =
            time_of(day, SIDEREAL_DAY_S).sidereal_angle_rad - time_of(day, 0).sidereal_angle_rad;
        worst = fmax(worst, fabs(remainder(turned, CELESTIAL_TAU)));
    }
    CHECK(worst < 0.14 * CELESTIAL_RAD_PER_DEG);
    SimClock clock;
    clock_init(&clock);
    const SkyLight light = sky_light_at(&clock);
    const double before = star_time_at(&clock, &light).sidereal_angle_rad;
    clock_set_calendar(&clock, clock.day_of_year + 365, clock.day_s);
    const double after = star_time_at(&clock, &light).sidereal_angle_rad;
    CHECK_NEAR(after - before, 365 * CELESTIAL_TAU, 1e-6); /* the sun's own turn is taken off */
}

TEST_F(Night, no_star_shows_by_day_and_almost_none_before_the_end_of_civil_twilight) {
    CHECK_INT(draw_at(fixture, NEW_MOON_DAY, 12).count, 0);
    CHECK_INT(draw_at(fixture, NEW_MOON_DAY, 19.25f).count, 0); /* sunset */
    const StarTime civil = { 0, 0, stars_limiting_magnitude(3.41f) };
    CHECK_INT(draw(fixture, sky_of(-0.9f, 0, 80), civil).count, 0);
    CHECK_INT(draw(fixture, sky_of(-1.5f, 0, 80), civil).count, 1);
}

TEST_F(Night, stars_come_out_through_the_dusk) {
    int32_t before = 0;
    for (float hour = 19.75f; hour < 21.6f; hour += 0.25f) {
        const int32_t now = draw_at(fixture, NEW_MOON_DAY, hour).count;
        CHECK(now > before || now == 0);
        before = now;
    }
    CHECK(before > 1500);
}

/* the screen shows a quarter of the sphere: 513 stars to magnitude 4 in all of it */
TEST_F(Night, full_moon_leaves_the_brightest_hundred_or_so) {
    const int32_t moonlit = draw_at(fixture, FULL_MOON_DAY, 0).count;
    CHECK(moonlit > 50 && moonlit < 130);
    CHECK(draw_at(fixture, NEW_MOON_DAY, 0).count > 15 * moonlit);
}

TEST_F(Night, star_low_in_the_sky_is_dimmer) {
    const Drawn high = draw(fixture, sky_of(2, 0, 90), (StarTime){ 0, 0, DARK });
    const Drawn low = draw(fixture, sky_of(2, 180, 60), (StarTime){ 0, 0, DARK }); /* 5 deg up */
    CHECK_INT(high.count, 1);
    CHECK_INT(low.count, 1);
    CHECK(low.cell.g < 0.9f * high.cell.g);
}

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

static bool night_setup(Night *fixture) {
    fixture->frame = (ViewFrame){ .cols = COLS + 1, .rows = ROWS + 1 };
    return view_out_init(&fixture->out, COLS, ROWS);
}

static void night_teardown(Night *fixture) {
    view_out_free(&fixture->out);
}

static const Stars *invented_sky(void) {
    static Stars stars;
    if (stars.x[0] == 0) {
        stars_init(&stars, SEED);
    }
    return &stars;
}

/* one white star; all the others are too faint to be seen */
static Stars *sky_of(float magnitude, float right_ascension_deg, float declination_deg) {
    static Stars stars;
    for (int32_t i = 0; i < STARS_TOTAL; i++) {
        stars.magnitude[i] = NEVER_SEEN;
    }
    stars.seed = SEED;
    stars.magnitude[0] = magnitude;
    put_star(&stars, 0, right_ascension_deg, declination_deg);
    return &stars;
}

/* its magnitude is the caller's: a block of stars that begins with one too faint is not looked at
 */
static void put_star(Stars *stars, int32_t i, float right_ascension_deg, float declination_deg) {
    stars->x[i] = cosf(declination_deg * RAD) * cosf(right_ascension_deg * RAD);
    stars->y[i] = cosf(declination_deg * RAD) * sinf(right_ascension_deg * RAD);
    stars->z[i] = sinf(declination_deg * RAD);
    stars->look[i] = cell_of('+', (Rgb){ 255, 255, 255 });
}

static Drawn draw(Night *night, const Stars *stars, StarTime time) {
    Grid *sky = &night->out.sky;
    grid_clear(sky);
    stars_draw_side(stars, time, &night->frame, &night->out);
    Drawn drawn = { 0 };
    for (int32_t i = 0; i < sky->cols * sky->rows; i++) {
        if (sky->cells[i].glyph != GLYPH_NONE && sky->cells[i].glyph != GLYPH_REACHED) {
            const int32_t count = drawn.count + 1;
            drawn = glyph_in(sky, i);
            drawn.count = count;
        }
    }
    return drawn;
}

/* the format of grid.h, written out */
static Drawn glyph_in(const Grid *sky, int32_t i) {
    Cell cell = sky->cells[i];
    const bool diagonal = cell.glyph >= 128;
    const int32_t place = sky->flags[i] / 72, step = sky->flags[i] % 72;
    cell.glyph = (uint8_t)(cell.glyph % 128);
    return (
        Drawn){ .count = 1,
                .col = (float)(i % sky->cols + (place == 1 || diagonal)) + (float)(step % 6) / 6,
                .row = (float)(i / sky->cols + (place == 2 || diagonal)) + (float)(step / 6) / 12,
                .cell = cell };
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

/* the whole invented sky, in the light of that hour */
static Drawn draw_at(Night *night, int32_t day, float hour) {
    return draw(night, invented_sky(), time_of(day, (double)hour * CLOCK_HOUR_S));
}

static StarTime time_of(int32_t day, double day_s) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, day, day_s);
    const SkyLight light = sky_light_at(&clock);
    return star_time_at(&clock, &light);
}

static int32_t brighter_than(const Stars *stars, float magnitude) {
    int32_t count = 0;
    for (int32_t i = 0; i < STARS_NAKED_EYE; i++) {
        count += stars->magnitude[i] < magnitude;
    }
    return count;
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
