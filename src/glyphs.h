/* glyphs: how much ink and which direction, as characters, so every system that shades by
 * coverage or draws lines picks the same ones: coverage picks from the density ramp, a line picks
 * its glyph from its direction on screen. A shape of its own is a literal in its own file. */
#ifndef GLYPHS_H
#define GLYPHS_H
#include <math.h>
#include <stdint.h>

#include "grid.h"
#include "vec.h"

#define GLYPH_DENSITY_RAMP " .'`,:;-~+=*%#@" /* empty to solid */
#define GLYPH_DENSITY_STEPS ((int32_t)sizeof(GLYPH_DENSITY_RAMP) - 1)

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
#endif
