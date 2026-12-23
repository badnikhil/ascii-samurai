/* glyphs: the shared glyph vocabulary, so every system says the same thing with the same
 * character. Coverage picks from the density ramp, a line picks its glyph from its direction on
 * screen, and the named sets cover edges, arrows, rings and small things. Draw code takes its
 * glyphs from here instead of spelling literals. */
#ifndef GLYPHS_H
#define GLYPHS_H
#include <math.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

#define GLYPH_DENSITY_RAMP " .'`,:;-~+=*%#@" /* empty to solid */
#define GLYPH_DENSITY_STEPS ((int32_t)sizeof(GLYPH_DENSITY_RAMP) - 1)

#define GLYPH_EDGE_FLOOR '_'
#define GLYPH_ARROW_UP '^'
#define GLYPH_ARROW_DOWN 'v'
#define GLYPH_ARROW_LEFT '<'
#define GLYPH_ARROW_RIGHT '>'

#define GLYPH_RING_SMALL 'o'
#define GLYPH_RING_LARGE 'O'
#define GLYPH_RING_TALL '0'
#define GLYPH_RING_LEFT_HALF '('
#define GLYPH_RING_RIGHT_HALF ')'

#define GLYPH_SMALL_HIGH_PAIR '"'
#define GLYPH_SMALL_HIGH '\''
#define GLYPH_SMALL_LOW_TAIL ','
#define GLYPH_SMALL_LOW '.'

#define GLYPH_TAN_22_5_DEG 0.41421356f /* below this a line reads as flat */
#define GLYPH_TAN_67_5_DEG 2.41421356f /* above this it reads as upright */

/* coverage 0..1 of the cell (clamped) to the ramp glyph with that much ink */
static inline char glyph_density(float coverage) {
    float step = clampf(coverage, 0, 1) * (float)(GLYPH_DENSITY_STEPS - 1);
    return GLYPH_DENSITY_RAMP[(int32_t)(step + 0.5f)];
}

/* The glyph of a straight line that runs (dcol, drow) cells across the screen, rows growing
 * downwards. A cell is CELL_ASPECT times taller than wide, so a 45 degree line on screen covers
 * two columns per row. */
static inline char glyph_direction(float dcol, float drow) {
    float across = fabsf(dcol), down = fabsf(drow) * CELL_ASPECT;
    if (down < across * GLYPH_TAN_22_5_DEG) {
        return '-';
    }
    if (down > across * GLYPH_TAN_67_5_DEG) {
        return '|';
    }
    return (dcol > 0) == (drow > 0) ? '\\' : '/';
}

/* the arrow head for a motion of (dcol, drow) cells on screen, by its larger part in pixels */
static inline char glyph_arrow(float dcol, float drow) {
    if (fabsf(drow) * CELL_ASPECT > fabsf(dcol)) {
        return drow < 0 ? GLYPH_ARROW_UP : GLYPH_ARROW_DOWN;
    }
    return dcol < 0 ? GLYPH_ARROW_LEFT : GLYPH_ARROW_RIGHT;
}
#endif
