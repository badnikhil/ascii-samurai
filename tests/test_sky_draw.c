/* where the sun and the moon stand on the screen of the side view, and what they look like */
#include "check.h"

#include <math.h>

#include "moon.h"
#include "sky_draw.h"
#include "stars.h"

#define COLS 320
#define ROWS 90
#define HORIZON_ROW 64 /* 0.72 of 90 */
#define SUMMER_DAY 172
#define FULL_MOON_DAY 187

static const ViewFrame FRAME = { .cols = COLS + 1, .rows = ROWS };
static const float DISC_AREA = PI_F / 4 * SKY_PATCH_COLS * SKY_PATCH_ROWS; /* cells */

static SkyLight light_at(int32_t day, double hour);
static const SkyAir *air_of(SkyLight light);
static ScreenPos middle_of(const SkyAir *air, int32_t patch);
static Rgbf patch_light(const SkyAir *air, int32_t patch, int32_t col, int32_t row);
static SkyLight night_with_moon(float phase_rad);
static SkyLight dusk_with_moon(float phase_rad);

TEST(sun_rises_on_the_right_and_sets_on_the_left) {
    for (int32_t day = 1; day <= 365; day += 13) {
        const float morning = middle_of(air_of(light_at(day, 8)), SKY_PATCH_SUN).col;
        const float noon = middle_of(air_of(light_at(day, 12)), SKY_PATCH_SUN).col;
        const float evening = middle_of(air_of(light_at(day, 16)), SKY_PATCH_SUN).col;
        CHECK(morning > COLS / 2 + 40);
        CHECK_NEAR(noon, COLS / 2, 0.5f);
        CHECK(evening < COLS / 2 - 40);
    }
}

/* 78.4 degrees up in June, 31.6 in December: stereographic rows 65.3 and 22.6, times 0.92 */
TEST(sun_stands_high_in_june_and_low_in_december) {
    const ScreenPos june = middle_of(air_of(light_at(172, 12)), SKY_PATCH_SUN);
    const ScreenPos december = middle_of(air_of(light_at(355, 12)), SKY_PATCH_SUN);
    CHECK_NEAR(june.row, HORIZON_ROW - 0.92f * 65.3f, 0.2f);
    CHECK_NEAR(december.row, HORIZON_ROW - 0.92f * 22.6f, 0.2f);
}

/* the whole disc: at the equinox it rises due east, at the very edge of the stars' picture */
TEST(whole_sun_is_on_the_screen_all_year_while_it_is_up) {
    int32_t up = 0, outside = 0;
    for (int32_t day = 1; day <= 365; day += 7) {
        for (double hour = 0; hour < 24; hour += 0.25) {
            const SkyLight light = light_at(day, hour);
            if (light.sun_dir.z > 0) {
                const Vec2 at = air_of(light)->patch_at[SKY_PATCH_SUN];
                up++;
                outside += at.x < 0 || at.y < 0 || at.x + SKY_PATCH_COLS > COLS * SKY_PATCH_SCALE ||
                           at.y > HORIZON_ROW * SKY_PATCH_SCALE;
            }
        }
    }
    CHECK(up > 2000);
    CHECK_INT(outside, 0);
}

/* It passes from the northern half of the sky to the folded southern one twice a summer's day. */
TEST(sun_and_moon_never_jump) {
    SkyLight before = light_at(SUMMER_DAY, 0);
    float farthest = 0;
    for (double minute = 1; minute < 24 * 60; minute++) {
        const SkyLight now = light_at(SUMMER_DAY, minute / 60);
        const ScreenPos a = middle_of(air_of(before), SKY_PATCH_SUN);
        const ScreenPos b = middle_of(air_of(now), SKY_PATCH_SUN);
        farthest = fmaxf(farthest, hypotf(b.col - a.col, 2 * (b.row - a.row)));
        before = now;
    }
    CHECK(farthest < 2);
}

TEST(sun_disc_is_round_and_leaves_the_corners_free) {
    const SkyAir *air = air_of(light_at(SUMMER_DAY, 12));
    float area = 0;
    for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
        const Rgbf cell = patch_light(air, SKY_PATCH_SUN, i % SKY_PATCH_COLS, i / SKY_PATCH_COLS);
        area += fmaxf(cell.r, 0);
    }
    CHECK_REL(area, DISC_AREA, 0.02f);
    CHECK(patch_light(air, SKY_PATCH_SUN, 0, 0).r < 0);
    CHECK(patch_light(air, SKY_PATCH_SUN, SKY_PATCH_COLS - 1, SKY_PATCH_ROWS - 1).r < 0);
    CHECK_NEAR(patch_light(air, SKY_PATCH_SUN, SKY_PATCH_COLS / 2, 0).r, 1, 0.3f);
}

/* Each cell against its light at full moon, times the part of it that the disc fills, which is the
 * light of the sun's disc there: so the seas of the moon do not count. */
TEST(lit_part_of_the_moon_is_that_of_its_phase) {
    static float full[SKY_PATCH_ROWS * SKY_PATCH_COLS], filled[SKY_PATCH_ROWS * SKY_PATCH_COLS];
    const SkyAir *air = air_of(light_at(SUMMER_DAY, 12));
    for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
        filled[i] = patch_light(air, SKY_PATCH_SUN, i % SKY_PATCH_COLS, i / SKY_PATCH_COLS).r;
    }
    air = air_of(dusk_with_moon(0));
    for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
        full[i] = patch_light(air, SKY_PATCH_MOON, i % SKY_PATCH_COLS, i / SKY_PATCH_COLS).r;
    }
    const float phases_deg[] = { 30, 60, 90, 120, -120, 140 };
    for (int32_t p = 0; p < 6; p++) {
        const float phase = phases_deg[p] * PI_F / 180;
        air = air_of(dusk_with_moon(phase));
        float lit = 0;
        for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
            const float now =
                patch_light(air, SKY_PATCH_MOON, i % SKY_PATCH_COLS, i / SKY_PATCH_COLS).r;
            lit += full[i] > 0 ? now / full[i] * filled[i] : 0;
        }
        CHECK_NEAR(lit / DISC_AREA, (1 + cosf(phase)) / 2, 0.03f);
    }
}

/* two years of moons between thin and nearly full, up in the sky at any hour */
TEST(moon_is_lit_on_the_side_of_the_sun_as_the_screen_shows_it) {
    int32_t seen = 0, astray = 0;
    for (int32_t day = 1; day <= 365; day += 2) {
        for (double hour = 0.5; hour < 24; hour += 3) {
            const SkyLight light = light_at(day, hour);
            if (light.moon_dir.z < 0 || fabsf(light.moon_phase_rad) < 0.7f ||
                fabsf(light.moon_phase_rad) > 2.6f) {
                continue;
            }
            const SkyAir *air = air_of(light);
            const ScreenPos sun = middle_of(air, SKY_PATCH_SUN);
            const ScreenPos moon = middle_of(air, SKY_PATCH_MOON);
            Vec2 bright = { 0, 0 };
            for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
                const int32_t col = i % SKY_PATCH_COLS, row = i / SKY_PATCH_COLS;
                const float shine = fmaxf(patch_light(air, SKY_PATCH_MOON, col, row).r, 0);
                bright.x += shine * ((float)col + 0.5f - SKY_PATCH_COLS / 2.0f);
                bright.y += shine * 2 * ((float)row + 0.5f - SKY_PATCH_ROWS / 2.0f);
            }
            const Vec2 toward_sun = { sun.col - moon.col, 2 * (sun.row - moon.row) };
            seen++;
            astray += vec2_dot(vec2_norm(bright), vec2_norm(toward_sun)) < cosf(0.4f);
        }
    }
    CHECK(seen > 300);
    CHECK_INT(astray, 0);
}

/* the third evening after new moon: the dark part shines at night and is not there in daylight */
TEST(earth_lights_the_dark_part_of_a_thin_moon_at_night_only) {
    const int32_t dark_col = SKY_PATCH_COLS / 2, dark_row = 2;
    SkyLight light = night_with_moon(2.6f);
    const float at_night = patch_light(air_of(light), SKY_PATCH_MOON, dark_col, dark_row).b;
    light.sky_lux = 10000;
    const float by_day = patch_light(air_of(light), SKY_PATCH_MOON, dark_col, dark_row).b;
    CHECK(at_night > 0.05f);
    CHECK(by_day < 0.001f);
    const float half = patch_light(air_of(night_with_moon(PI_F / 2)), SKY_PATCH_MOON, 16, 5).b;
    CHECK(half < 0.03f);
}

/* no cell of the disc is free, lit or not: a star behind it is covered */
TEST(dark_part_of_the_moon_covers_the_sky) {
    const SkyAir *air = air_of(night_with_moon(PI_F));
    for (int32_t col = 1; col < SKY_PATCH_COLS - 1; col++) {
        CHECK(patch_light(air, SKY_PATCH_MOON, col, SKY_PATCH_ROWS / 2).r >= 0);
    }
    CHECK(patch_light(air, SKY_PATCH_MOON, 0, 0).r < 0);
}

/* 2500 cd/m2 against 5200 of the sky at noon */
TEST(moon_is_pale_by_day) {
    SkyLight light = night_with_moon(0);
    const float at_night = patch_light(air_of(light), SKY_PATCH_MOON, 10, 7).r;
    light.sky_lux = 16300;
    const float by_day = patch_light(air_of(light), SKY_PATCH_MOON, 10, 7).r;
    CHECK_NEAR(by_day / at_night, 0.325f, 0.01f);
}

TEST(moon_has_dark_plains) {
    const SkyAir *air = air_of(night_with_moon(0));
    const float land = patch_light(air, SKY_PATCH_MOON, SKY_PATCH_COLS / 2, 7).r;
    const float plain = patch_light(air, SKY_PATCH_MOON, SKY_PATCH_COLS / 2 + 3, 2).r;
    CHECK(plain > 0.3f * land && plain < 0.7f * land);
}

/* its light goes down with its height, or the air round it would bleach it: orange, not yellow */
TEST(low_sun_is_orange_and_a_high_one_white) {
    const Rgbf low = patch_light(air_of(light_at(SUMMER_DAY, 19.2)), SKY_PATCH_SUN, 10, 5);
    const Rgbf high = patch_light(air_of(light_at(SUMMER_DAY, 12)), SKY_PATCH_SUN, 10, 5);
    CHECK(low.g < 0.5f * low.r && low.b < 0.1f * low.r && low.r < 0.6f);
    CHECK(high.b > 0.8f * high.r);
    CHECK_NEAR(high.r, 1, 0.01f);
}

/* the patches add light to the sky behind; full cover adds none */
TEST(sun_and_moon_are_gone_behind_a_covered_sky) {
    const SkyLight noon = light_at(SUMMER_DAY, 12), night = night_with_moon(0);
    const SkyLight dull = sky_light_under_clouds(&noon, 1);
    const SkyLight dark = sky_light_under_clouds(&night, 1);
    const SkyLight hazy = sky_light_under_clouds(&noon, 0.5f);
    CHECK_NEAR(patch_light(air_of(dull), SKY_PATCH_SUN, 10, 5).g, 0, 1e-3f);
    CHECK_NEAR(patch_light(air_of(dark), SKY_PATCH_MOON, 10, 9).g, 0, 1e-3f);
    const float sun = patch_light(air_of(hazy), SKY_PATCH_SUN, 10, 5).g;
    CHECK(sun > 0.3f && sun < 0.9f);
}

TEST(rising_moon_is_orange_and_a_high_one_is_not) {
    SkyLight low = night_with_moon(0), high = low;
    low.moon_dir = (Vec3){ 0.9997f, 0, 0.025f };
    high.moon_dir = (Vec3){ 0, -0.5f, 0.866f };
    const Rgbf orange = patch_light(air_of(low), SKY_PATCH_MOON, 10, 9);
    const Rgbf pale = patch_light(air_of(high), SKY_PATCH_MOON, 10, 9);
    CHECK(orange.b < 0.35f * orange.r);
    CHECK(pale.b > 0.65f * pale.r);
}

/* the net's own colours, against where the sun is drawn */
TEST(air_is_brightest_where_the_sun_is_shown) {
    const SkyAir *air = air_of(light_at(FULL_MOON_DAY, 18.6));
    int32_t best = 0;
    for (int32_t i = 0; i < SKY_AIR_ROWS * SKY_AIR_COLS; i++) {
        const Rgbf *cells = air->light[0];
        best = rgbf_luminance(cells[i]) > rgbf_luminance(cells[best]) ? i : best;
    }
    const ScreenPos sun = middle_of(air, SKY_PATCH_SUN);
    CHECK_NEAR(best % SKY_AIR_COLS * 4, sun.col, 4);
    CHECK_NEAR(best / SKY_AIR_COLS * (HORIZON_ROW / 32.0f), sun.row, 3);
    CHECK_REL(air->horizon, HORIZON_ROW / (ROWS - 1.0f), 1e-5f);
}

/* full moon at midnight, low in the summer's south: its halo stands round the disc on the screen */
TEST(halo_of_the_moon_is_where_the_moon_is_shown) {
    const SkyAir *air = air_of(light_at(FULL_MOON_DAY, 0.2));
    int32_t best = 0;
    for (int32_t i = 0; i < SKY_AIR_ROWS * SKY_AIR_COLS; i++) {
        const Rgbf *cells = air->light[0];
        best = rgbf_luminance(cells[i]) > rgbf_luminance(cells[best]) ? i : best;
    }
    const ScreenPos moon = middle_of(air, SKY_PATCH_MOON);
    CHECK_NEAR(best % SKY_AIR_COLS * 4, moon.col, 4);
    CHECK_NEAR(best / SKY_AIR_COLS * (HORIZON_ROW / 32.0f), moon.row, 3);
}

/* the evening of the new moon, 20 hours old: nothing of it. Two evenings later it is there. */
TEST(moon_within_a_day_of_new_is_not_seen) {
    float brightest[2] = { 0, 0 };
    const double evenings[2] = { 172, 174 };
    for (int32_t e = 0; e < 2; e++) {
        const SkyAir *air = air_of(light_at((int32_t)evenings[e], 19.7));
        for (int32_t i = 0; i < SKY_PATCH_COLS * SKY_PATCH_ROWS; i++) {
            const Rgbf cell =
                patch_light(air, SKY_PATCH_MOON, i % SKY_PATCH_COLS, i / SKY_PATCH_COLS);
            brightest[e] = fmaxf(brightest[e], cell.r);
        }
    }
    CHECK_NEAR(brightest[0], 0, 0.0);
    CHECK(brightest[1] > 0.5f);
}

/* 0.21 per air mass, 12 of them at 4 degrees and 1.15 at 60: a tenth of the light */
TEST(light_of_the_earth_on_a_low_moon_is_lost_in_the_air) {
    SkyLight high = night_with_moon(2.6f), low = high;
    high.moon_dir = (Vec3){ -0.5f, 0, 0.866f };
    low.moon_dir = (Vec3){ -0.9976f, 0, 0.0698f };
    const float seen_high = patch_light(air_of(high), SKY_PATCH_MOON, 10, 2).b;
    const float seen_low = patch_light(air_of(low), SKY_PATCH_MOON, 10, 2).b;
    CHECK(seen_low < 0.15f * seen_high && seen_low > 0.05f * seen_high);
}

TEST(glyphs_of_the_sky_are_gone_before_the_first_star) {
    CHECK(air_of(light_at(SUMMER_DAY, 12))->grain > 0.5f);
    for (double hour = 19; hour < 21; hour += 0.02) {
        const SkyLight light = light_at(SUMMER_DAY, hour);
        const bool star_shows = stars_limiting_magnitude(light.sky_lux) > -1.5f;
        CHECK(!star_shows || air_of(light)->grain == 0);
    }
}

static SkyLight light_at(int32_t day, double hour) {
    SimClock clock;
    clock_init(&clock);
    clock_set_calendar(&clock, day, hour * CLOCK_HOUR_S);
    return sky_light_at(&clock);
}

/* only `air` of the ViewOut is touched */
static const SkyAir *air_of(SkyLight light) {
    static ViewOut out;
    sky_draw_side(&light, &FRAME, &out);
    return &out.air;
}

static ScreenPos middle_of(const SkyAir *air, int32_t patch) {
    const Vec2 at = air->patch_at[patch];
    return (ScreenPos){ (at.x + SKY_PATCH_COLS / 2.0f) / SKY_PATCH_SCALE,
                        (at.y + SKY_PATCH_ROWS / 2.0f) / SKY_PATCH_SCALE, 0 };
}

static Rgbf patch_light(const SkyAir *air, int32_t patch, int32_t col, int32_t row) {
    return air->patches[row][patch * SKY_PATCH_COLS + col];
}

static SkyLight night_with_moon(float phase_rad) {
    return sky_light_from((Vec3){ -0.8f, 0.36f, -0.48f }, (Vec3){ 0, -0.6f, 0.8f }, phase_rad);
}

/* too bright a sky for the light of the earth on the moon */
static SkyLight dusk_with_moon(float phase_rad) {
    SkyLight light = night_with_moon(phase_rad);
    light.sky_lux = 300;
    return light;
}
