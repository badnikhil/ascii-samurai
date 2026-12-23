/* ground_palette: the colours of the ground and the sea. A paper is what a cell shows round its ink
 * (CELL_PAPER), one for each material and, on the map, for each kind of country; a mark is a glyph
 * and how bright it stands on the paper. */
#ifndef GROUND_PALETTE_H
#define GROUND_PALETTE_H
#include <stdint.h>

#include "biome.h"
#include "grid.h"
#include "ground_material.h"
#include "rgbf.h"

enum {
    /* papers after those of the materials */
    GROUND_TURF = GROUND_MATERIALS, /* earth so far off that its grass is only a colour */
    GROUND_SUBSOIL,
    GROUND_SEA,
    GROUND_NEAR_PAPERS,
    GROUND_ON_MAP = GROUND_NEAR_PAPERS, /* one for each Biome, bright and far apart */
    GROUND_PAPERS = GROUND_ON_MAP + BIOME_COUNT
};
#define GROUND_MARKS 16 /* the most marks a paper has */
#define GROUND_SHADES 64
#define GROUND_LEVEL_SHADE 32        /* of level ground: brighter above, darker below */
#define GROUND_SHADES_PER_STOP 10.0f /* a stop is twice the light */

/* The marks of a paper. Those that follow a line come in fours, _ / | \ in this order. */
enum {
    MARK_PLAIN = 0,
    MARK_CRUMBS = 1, /* on earth: 6 of them */
    MARK_PEBBLE = 7,
    MARK_FLAT_SAND = 8, /* after the RIPPLE_STEPS marks of a ripple */
    MARK_GRAIN,
    MARK_DIM_GRAIN,
    MARK_SHEEN = 1, /* on wet sand */
    MARK_SHELL,
    MARK_ROCK = 1,  /* one of 4 tones; on the ground only this one, the shade does the rest */
    MARK_CRACK = 4, /* on rock: a line */
    MARK_LICHEN = 8,
    MARK_CONTOUR = 12, /* a line */
    MARK_CALM_SEA = 2,
    MARK_CREST = 4, /* on the sea: low, middle and high in the cell; then the same, bright */
    MARK_BRIGHT_CREST = 7,
    MARK_WAVELET = 10,
    MARK_EDGE,
    MARK_SURF,
    MARK_FOAM
};

typedef struct { /* [(paper * GROUND_MARKS + mark) * GROUND_SHADES + shade], the shade of the sea is
                    its depth */
    FlaggedCell cells[GROUND_PAPERS * GROUND_MARKS * GROUND_SHADES];
} GroundPalette;

/* The land behind the cut, paler the farther it is: the air in between is as bright as the sky. */
#define BEHIND_MAX_M 30 /* as far as it is told apart, a step for each metre */
#define BEHIND_TONES 8  /* the first marks: only paper, from shade to light */
enum {
    BEHIND_DOT = BEHIND_TONES,
    BEHIND_TUFT,
    BEHIND_PROFILE, /* these three only for their ink: a line along the land, */
    BEHIND_CREST,   /* one along its upper edge, */
    BEHIND_EDGE,    /* and one along the cut, equally bright on every paper */
    BEHIND_MARKS
};
typedef struct {
    FlaggedCell cells[BEHIND_MAX_M + 1][GROUND_NEAR_PAPERS][BEHIND_MARKS];
} BehindPalette;

void ground_palette_make(GroundPalette *palette);
void ground_behind_make(BehindPalette *palette);
/* the colour of level ground of a material close by, before any light and mark; linear */
Rgbf ground_paper(GroundMaterial material);
/* the colour of level ground of that kind on the map, as its cells show it */
Rgb ground_map_colour(Biome biome);
#endif
