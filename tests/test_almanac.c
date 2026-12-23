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
#define ORDINARY_DAY 175 /* waxing crescent: the moon rises, stands highest and sets */
#define ORDINARY_DAY_PAGE "tests/golden/almanac_day_175.txt"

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

/* The number of the first line on which the text and the file differ, 0 when they are the same,
 * -1 when either is missing. */
static int32_t first_different_line(const char *text, const char *path) {
    FILE *file = fopen(path, "r");
    if (!file || !text) {
        if (file) {
            fclose(file);
        }
        return -1;
    }
    int32_t line = 1;
    int expected = fgetc(file);
    while (expected != EOF && expected == *text) {
        line += *text++ == '\n';
        expected = fgetc(file);
    }
    fclose(file);
    return expected == EOF && *text == '\0' ? 0 : line;
}

/* The stored page was worked out from the model's equations by a separate program, not copied
 * from this one. After an intended change of the output: `./game --almanac 175 >` the file,
 * then read `git diff tests/golden`. */
TEST(ordinary_day_matches_the_stored_page) {
    char *text = almanac_text(ORDINARY_DAY);
    CHECK_INT(first_different_line(text, ORDINARY_DAY_PAGE), 0);
    free(text);
}

/* A phase lasts 3.7 days; each day here is within a day of the middle of its phase. */
TEST(phases_are_named_in_order_through_the_month) {
    static const struct {
        int32_t day_of_year;
        const char *line;
    } PHASES[] = {
        { 172, "moon        new," },           { 175, "moon        waxing crescent," },
        { 179, "moon        first quarter," }, { 182, "moon        waxing gibbous," },
        { 186, "moon        full," },          { 190, "moon        waning gibbous," },
        { 194, "moon        last quarter," },  { 197, "moon        waning crescent," },
    };
    for (size_t i = 0; i < sizeof PHASES / sizeof PHASES[0]; i++) {
        char *text = almanac_text(PHASES[i].day_of_year);
        CHECK(has_line(text, PHASES[i].line));
        free(text);
    }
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
