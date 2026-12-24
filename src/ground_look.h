/* ground_look: what bare ground and the sea look like, cell by cell, from above and cut open: which
 * paper of ground_palette and which mark on it (crumbs of soil, wind ripples, cracks, pebbles,
 * height lines, waves). A look depends on the place in the world and on the zoom, never
 * on the camera, so the ground stands still while the picture moves over it. Only the sea and the
 * edge it washes move. */
#ifndef GROUND_LOOK_H
#define GROUND_LOOK_H
#include <stdbool.h>
#include <stdint.h>

#include "clock.h"
#include "ground_palette.h"
#include "vec.h"

/* An index into the GroundPalette, or, with GROUND_TIDAL set, a place that is or may be under
 * water: how high it lies and the noise there, for ground_look_waves to work out. */
typedef uint32_t LookCode;
#define GROUND_TIDAL 0x40000000u

#define GROUND_LOOK_COLS 128 /* the most cells ground_look_row takes at a time */

/* The cells of both views are cells of the world: number (col, row) counts from the world's origin
 * to the east and to the SOUTH, or in the side view down. */
typedef struct {
    float m_per_col, m_per_row;
    Vec2 offset_m; /* 0, but not while the zoom glides (view_frame_gliding) */
} LookLattice;

typedef struct { /* some cells of one row, west to east */
    int32_t col, row, count;
    int32_t stride; /* 1; 2: every other cell. Only for ground_look_row and ground_cut_row */
} LookSpan;

typedef struct {
    /* metres; index 0 is one cell, or stride, west of the span, and there is one more to the
     * east */
    const float *south, *here, *north;
    /* how far the land rises over a metre round each cell of the span: what it is made of goes by
     * that. Not used on a map */
    const float *rise_north, *rise_east;
    const float *stream_root_m; /* index 0 is the first of the span */
    /* What the map of the island says lies there, a GroundMaterial. On a map it is the paper of the
     * kind of country, or GROUND_EARTH where there is none and the shape of the land says it all.
     */
    const int32_t *soil;
    /* Lays `soil` for those cells of the row that are `wanted`, not 0: sea, rock and pebbles are
     * what they are whatever the map says. NULL: it is laid already.
     * PERF: saves about a tenth of the time on bare rock. */
    void (*lay_soil)(void *from, int32_t row, const int32_t *wanted);
    void *from;
} LookRelief;

typedef struct { /* of the row south of the present one, for the cracks in the rock */
    int32_t row;
    float blocks[2][GROUND_LOOK_COLS + 1];
} LookMemory;

/* The rows of the same columns come one after the other from south to north, with one memory; for
 * the first one memory->row is any number that is not the row's or a neighbour's. */
void ground_look_row(const LookLattice *lattice, float sea_level_m, LookSpan span,
                     const LookRelief *relief, LookMemory *memory, LookCode *out_codes);
/* codes -> indices into the palette */
void ground_look_waves(const LookLattice *lattice, float wave_s, LookSpan span,
                       const LookCode *codes, int32_t *out_cells);

/* The cut through the ground. What a cell of it would show as rock, soil or sand does not depend on
 * how deep it lies: ground_cut_row packs all of that, and how the borders fray there, in one
 * number. The rows go up, with one memory, like those of ground_look_row. */
typedef uint32_t CutCode;
void ground_cut_row(const LookLattice *lattice, LookSpan span, LookMemory *memory,
                    CutCode *out_codes);

typedef struct {         /* a row of the cut, a value for each column */
    const float *deep_m; /* below the surface; not above 0: the cell is left alone */
    const float *soil_m; /* ground_soil_m and ground_material_at of the surface */
    const int32_t *material;
    const CutCode *codes;
} CutRow;
void ground_section_row(const LookLattice *lattice, float sea_level_m, LookSpan span, CutRow row,
                        int32_t *cells);
/* the same for the water, deep_m below its surface, and for the row of the surface itself; they
 * need neither soil nor material */
void ground_section_sea(const LookLattice *lattice, float wave_s, LookSpan span, CutRow row,
                        int32_t *cells);
void ground_section_waves(const LookLattice *lattice, float wave_s, LookSpan span, CutRow row,
                          int32_t *cells);

/* the colour of calm water so deep below the surface, as the paper of its cells shows it */
Rgb ground_sea_colour(const GroundPalette *palette, float deep_m);

/* the time that ground_look_waves takes, `alpha` between two steps; it starts again every 64 s
 * without a jump in the picture */
float ground_wave_s(const SimClock *clock, float alpha);

static inline float look_x(const LookLattice *lattice, int32_t col) {
    return ((float)col + 0.5f) * lattice->m_per_col + lattice->offset_m.x;
}

static inline float look_y(const LookLattice *lattice, int32_t row) {
    return -((float)row + 0.5f) * lattice->m_per_row + lattice->offset_m.y;
}

static inline bool look_is_map(const LookLattice *lattice) { /* a cell covers metres */
    return lattice->m_per_row > 1;
}
#endif
