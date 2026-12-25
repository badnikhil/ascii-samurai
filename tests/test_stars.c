#include <math.h>
#include <string.h>

#include "check.h"

#include "celestial.h"
#include "fnv.h"
#include "sky_view.h"
#include "stars.h"
#include "stars_fixture.h"

#define FULL_MOON_DAY 187

static const Stars *invented_sky(void);
static Drawn draw_at(Night *night, int32_t day, float hour);
static StarTime time_of(int32_t day, double day_s);
static int32_t brighter_than(const Stars *stars, float magnitude);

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

static const Stars *invented_sky(void) {
    static Stars stars;
    if (stars.x[0] == 0) {
        stars_init(&stars, SEED);
    }
    return &stars;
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
