/* The printed day of sun and moon (src/almanac.c): the lines a reader checks the sky by. */
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "almanac.h"
#include "celestial.h"
#include "check.h"

#define JUNE_SOLSTICE_DAY 172 /* also the day of the calendar's first new moon */
#define FULL_MOON_DAY 186
#define FIRST_QUARTER_DAY 179

/* The almanac of one day at the site as a string the caller frees; NULL if memory ran out. */
static char *almanac_text(int32_t day_of_year) {
    char *text = NULL;
    size_t size = 0;
    FILE *out = open_memstream(&text, &size);
    if (!out) {
        return NULL;
    }
    almanac_print(out, day_of_year, SITE_LATITUDE_RAD);
    fclose(out);
    return text;
}

static bool has_line(const char *text, const char *line) {
    return text && strstr(text, line) != NULL;
}

TEST(solstice_day_shows_the_sun) {
    char *text = almanac_text(JUNE_SOLSTICE_DAY);
    CHECK(has_line(text, "sunrise     04:44:38  azimuth  60.3 deg NE"));
    CHECK(has_line(text, "day length  14:30:43"));
    CHECK(has_line(text, "00:00   -31.6      0.0 N      sun down"));
    CHECK(has_line(text, "12:00   +78.4    180.0 S        0.41 m toward   0.0 deg N"));
    free(text);
}

TEST(solstice_day_shows_the_new_moon_beside_the_sun) {
    char *text = almanac_text(JUNE_SOLSTICE_DAY);
    CHECK(has_line(text, "moon        new, 0 % lit at noon"));
    CHECK(has_line(text, "moonrise    04:59:"));
    CHECK(has_line(text, "highest     12:27:"));
    CHECK(has_line(text, "12:00   +78.4    180.0 S        0.41 m toward   0.0 deg N       +77.5"));
    free(text);
}

TEST(full_moon_day_shows_it_rising_at_sunset) {
    char *text = almanac_text(FULL_MOON_DAY);
    CHECK(has_line(text, "sunset      19:12:"));
    CHECK(has_line(text, "moon        full, 100 % lit at noon"));
    CHECK(has_line(text, "moonrise    19:15:"));
    free(text);
}

TEST(an_event_that_skips_the_day_says_so) {
    char *full = almanac_text(FULL_MOON_DAY);
    char *quarter = almanac_text(FIRST_QUARTER_DAY);
    CHECK(has_line(full, "highest     none on this day"));
    CHECK(has_line(quarter, "moonset     none on this day"));
    free(full);
    free(quarter);
}
