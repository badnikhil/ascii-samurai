/* The printed day of sun and moon (src/almanac.c): the lines a reader checks the sky by. */
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "almanac.h"
#include "celestial.h"
#include "check.h"
#include "selftest.h"

#define JUNE_SOLSTICE_DAY 172 /* also the day of the calendar's first new moon */
#define FULL_MOON_DAY 186
#define FIRST_QUARTER_DAY 179

static int32_t test_solstice_day_shows_the_sun(void);
static int32_t test_solstice_day_shows_the_new_moon_beside_the_sun(void);
static int32_t test_full_moon_day_shows_it_rising_at_sunset(void);
static int32_t test_an_event_that_skips_the_day_says_so(void);

int32_t test_almanac_run(void) {
    return test_solstice_day_shows_the_sun() +
           test_solstice_day_shows_the_new_moon_beside_the_sun() +
           test_full_moon_day_shows_it_rising_at_sunset() +
           test_an_event_that_skips_the_day_says_so();
}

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

static int32_t test_solstice_day_shows_the_sun(void) {
    int32_t failures = 0;
    char *text = almanac_text(JUNE_SOLSTICE_DAY);
    CHECK(has_line(text, "sunrise     04:44:38  azimuth  60.3 deg NE"), "sunrise line");
    CHECK(has_line(text, "day length  14:30:43"), "day length line");
    CHECK(has_line(text, "00:00   -31.6      0.0 N      sun down"), "midnight row");
    CHECK(has_line(text, "12:00   +78.4    180.0 S        0.41 m toward   0.0 deg N"),
          "noon row: the post's shadow is 0.41 m long and points north");
    free(text);
    return failures;
}

static int32_t test_solstice_day_shows_the_new_moon_beside_the_sun(void) {
    int32_t failures = 0;
    char *text = almanac_text(JUNE_SOLSTICE_DAY);
    CHECK(has_line(text, "moon        new, 0 % lit at noon"), "phase line");
    CHECK(has_line(text, "moonrise    04:59:"), "the new moon rises a quarter of an hour after");
    CHECK(has_line(text, "highest     12:27:"), "and culminates half an hour after the sun");
    CHECK(has_line(text, "12:00   +78.4    180.0 S        0.41 m toward   0.0 deg N       +77.5"),
          "noon row: the moon stands a degree from the sun");
    free(text);
    return failures;
}

static int32_t test_full_moon_day_shows_it_rising_at_sunset(void) {
    int32_t failures = 0;
    char *text = almanac_text(FULL_MOON_DAY);
    CHECK(has_line(text, "sunset      19:12:"), "sunset line");
    CHECK(has_line(text, "moon        full, 100 % lit at noon"), "phase line");
    CHECK(has_line(text, "moonrise    19:15:"), "the full moon rises as the sun sets");
    free(text);
    return failures;
}

static int32_t test_an_event_that_skips_the_day_says_so(void) {
    int32_t failures = 0;
    char *full = almanac_text(FULL_MOON_DAY);
    char *quarter = almanac_text(FIRST_QUARTER_DAY);
    CHECK(has_line(full, "highest     none on this day"), "no culmination on day 186");
    CHECK(has_line(quarter, "moonset     none on this day"), "no moonset on day 179");
    free(full);
    free(quarter);
    return failures;
}
