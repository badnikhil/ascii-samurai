#include "selftest.h"

#include <string.h>

#include "check.h"
#include "glyphs.h"

#define RAMP_SAMPLES 200

static int32_t test_density_ramp_runs_empty_to_solid(void);
static int32_t test_density_never_thins_as_coverage_grows(void);
static int32_t test_direction_follows_the_screen_angle(void);
static int32_t test_direction_ignores_which_end_is_first(void);
static int32_t test_arrow_points_along_the_larger_part(void);

int32_t test_glyphs_run(void) {
    return test_density_ramp_runs_empty_to_solid() + test_density_never_thins_as_coverage_grows() +
           test_direction_follows_the_screen_angle() + test_direction_ignores_which_end_is_first() +
           test_arrow_points_along_the_larger_part();
}

static int32_t test_density_ramp_runs_empty_to_solid(void) {
    int32_t failures = 0;
    CHECK(glyph_density(0.0f) == ' ', "no coverage is the empty glyph");
    CHECK(glyph_density(1.0f) == '@', "full coverage is the solid glyph");
    CHECK(glyph_density(-3.0f) == ' ' && glyph_density(7.0f) == '@', "coverage is clamped");
    CHECK(glyph_density(0.5f) == GLYPH_DENSITY_RAMP[GLYPH_DENSITY_STEPS / 2],
          "half coverage is the middle of the ramp");
    return failures;
}

static int32_t test_density_never_thins_as_coverage_grows(void) {
    int32_t failures = 0;
    const char *ramp = GLYPH_DENSITY_RAMP;
    int32_t previous = 0, seen = 1;
    for (int32_t i = 1; i <= RAMP_SAMPLES; i++) {
        const char *at = strchr(ramp, glyph_density((float)i / RAMP_SAMPLES));
        int32_t step = at ? (int32_t)(at - ramp) : -1;
        CHECK(step >= previous, "more coverage never picks an earlier ramp glyph");
        seen += step > previous;
        previous = step;
    }
    CHECK(seen == GLYPH_DENSITY_STEPS, "every ramp glyph is reachable");
    return failures;
}

static int32_t test_direction_follows_the_screen_angle(void) {
    int32_t failures = 0;
    CHECK(glyph_direction(1, 0) == '-', "along a row");
    CHECK(glyph_direction(0, 1) == '|', "along a column");
    CHECK(glyph_direction(2, -1) == '/', "two columns per row upwards is 45 degrees on screen");
    CHECK(glyph_direction(2, 1) == '\\', "two columns per row downwards");
    CHECK(glyph_direction(10, -1) == '-', "11 degrees still reads as flat");
    CHECK(glyph_direction(1, -3) == '|', "80 degrees reads as upright");
    return failures;
}

static int32_t test_direction_ignores_which_end_is_first(void) {
    int32_t failures = 0;
    CHECK(glyph_direction(-2, 1) == glyph_direction(2, -1), "a line has no head: / both ways");
    CHECK(glyph_direction(-2, -1) == glyph_direction(2, 1), "a line has no head: \\ both ways");
    CHECK(glyph_direction(-1, 0) == '-' && glyph_direction(0, -1) == '|', "axes both ways");
    return failures;
}

static int32_t test_arrow_points_along_the_larger_part(void) {
    int32_t failures = 0;
    CHECK(glyph_arrow(3, 1) == GLYPH_ARROW_RIGHT && glyph_arrow(-3, 1) == GLYPH_ARROW_LEFT,
          "mostly sideways");
    CHECK(glyph_arrow(1, -1) == GLYPH_ARROW_UP && glyph_arrow(1, 1) == GLYPH_ARROW_DOWN,
          "one row is two columns of pixels, so a diagonal in cells is mostly vertical");
    return failures;
}
