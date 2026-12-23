#include "check.h"

#include <string.h>

#include "glyphs.h"

#define RAMP_SAMPLES 200

TEST(density_ramp_runs_empty_to_solid) {
    /* no coverage is the empty glyph */
    CHECK(glyph_density(0.0f) == ' ');
    /* full coverage is the solid glyph */
    CHECK(glyph_density(1.0f) == '@');
    /* coverage is clamped */
    CHECK(glyph_density(-3.0f) == ' ' && glyph_density(7.0f) == '@');
    /* half coverage is the middle of the ramp */
    CHECK(glyph_density(0.5f) == GLYPH_DENSITY_RAMP[GLYPH_DENSITY_STEPS / 2]);
}

TEST(density_never_thins_as_coverage_grows) {
    const char *ramp = GLYPH_DENSITY_RAMP;
    int32_t previous = 0, seen = 1;
    for (int32_t i = 1; i <= RAMP_SAMPLES; i++) {
        const char *at = strchr(ramp, glyph_density((float)i / RAMP_SAMPLES));
        int32_t step = at ? (int32_t)(at - ramp) : -1;
        /* more coverage never picks an earlier ramp glyph */
        CHECK(step >= previous);
        seen += step > previous;
        previous = step;
    }
    /* every ramp glyph is reachable */
    CHECK_INT(seen, GLYPH_DENSITY_STEPS);
}

TEST(direction_follows_the_screen_angle) {
    /* along a row */
    CHECK(glyph_direction(1, 0) == '-');
    /* along a column */
    CHECK(glyph_direction(0, 1) == '|');
    /* two columns per row upwards is 45 degrees on screen */
    CHECK(glyph_direction(2, -1) == '/');
    /* two columns per row downwards */
    CHECK(glyph_direction(2, 1) == '\\');
    /* 11 degrees still reads as flat */
    CHECK(glyph_direction(10, -1) == '-');
    /* 80 degrees reads as upright */
    CHECK(glyph_direction(1, -3) == '|');
}

TEST(direction_ignores_which_end_is_first) {
    /* a line has no head: / both ways */
    CHECK(glyph_direction(-2, 1) == glyph_direction(2, -1));
    /* a line has no head: \\ both ways */
    CHECK(glyph_direction(-2, -1) == glyph_direction(2, 1));
    /* axes both ways */
    CHECK(glyph_direction(-1, 0) == '-' && glyph_direction(0, -1) == '|');
}

TEST(arrow_points_along_the_larger_part) {
    /* mostly sideways */
    CHECK(glyph_arrow(3, 1) == GLYPH_ARROW_RIGHT && glyph_arrow(-3, 1) == GLYPH_ARROW_LEFT);
    /* one row is two columns of pixels, so a diagonal in cells is mostly vertical */
    CHECK(glyph_arrow(1, -1) == GLYPH_ARROW_UP && glyph_arrow(1, 1) == GLYPH_ARROW_DOWN);
}
