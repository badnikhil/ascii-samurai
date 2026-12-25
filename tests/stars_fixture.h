/* stars_fixture: what the tests of stars share: test_stars.c, test_stars_draw.c. */
#ifndef STARS_FIXTURE_H
#define STARS_FIXTURE_H
#include <math.h>

#include "celestial.h"
#include "stars.h"

#define SEED 7u
#define COLS 320
#define ROWS 90
#define RAD ((float)CELESTIAL_RAD_PER_DEG)
#define NEW_MOON_DAY 172
#define DARK 6.3f
#define NEVER_SEEN 99.0f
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

static inline bool night_setup(Night *fixture);
static inline void night_teardown(Night *fixture);
static inline Stars *sky_of(float magnitude, float right_ascension_deg, float declination_deg);
static inline void put_star(Stars *stars, int32_t i, float right_ascension_deg,
                            float declination_deg);
static inline Drawn draw(Night *night, const Stars *stars, StarTime time);
static inline Drawn glyph_in(const Grid *sky, int32_t i);

static inline bool night_setup(Night *fixture) {
    fixture->frame = (ViewFrame){ .cols = COLS + 1, .rows = ROWS + 1 };
    return view_out_init(&fixture->out, COLS, ROWS);
}

static inline void night_teardown(Night *fixture) {
    view_out_free(&fixture->out);
}

/* one white star; all the others are too faint to be seen */
static inline Stars *sky_of(float magnitude, float right_ascension_deg, float declination_deg) {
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
static inline void put_star(Stars *stars, int32_t i, float right_ascension_deg,
                            float declination_deg) {
    stars->x[i] = cosf(declination_deg * RAD) * cosf(right_ascension_deg * RAD);
    stars->y[i] = cosf(declination_deg * RAD) * sinf(right_ascension_deg * RAD);
    stars->z[i] = sinf(declination_deg * RAD);
    stars->look[i] = cell_of('+', (Rgb){ 255, 255, 255 });
}

static inline Drawn draw(Night *night, const Stars *stars, StarTime time) {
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
static inline Drawn glyph_in(const Grid *sky, int32_t i) {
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
#endif
