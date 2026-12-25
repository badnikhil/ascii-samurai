/* ground_code: how ground_look.c writes a cell down in one number, for itself and for ground_sea.c,
 * and the scale of their patterns. Nobody else reads these bits. */
#ifndef GROUND_CODE_H
#define GROUND_CODE_H
#include <stdint.h>

#include "ground_look.h"
#include "vec.h"

/* Sizes in metres, right for this zoom and closer. Further out a pattern is drawn two, four ..
 * times as large, or its details would be smaller than a cell. */
#define FINE_M_PER_COL (1 / 8.0f)

#define SWASH_M 0.04f /* the edge of the sea rises and falls by this */
#define TIDAL_UNITS_PER_M 4096.0f
#define TIDAL_HEIGHT_BITS 16 /* of a tidal code; above them the shade it has when dry .. */
#define TIDAL_NOISE_SHIFT 22 /* .. and the noise, in 8 bits */
#define TIDAL_NOISE_MAX 255.0f
#define SEA_SHADES_PER_M 8.0f

/* the bits of a CutCode */
#define CUT_WET_SAND_SHIFT 4 /* after the 4 bits of the rock's mark */
#define CUT_GRAIN_SHIFT 6
#define CUT_PEBBLES_SHIFT 7
#define CUT_EARTH_SHIFT 10
#define CUT_SUBSOIL_SHIFT 13
#define CUT_NOISE_SHIFT 16
#define CUT_NOISE_MAX 1023.0f
#define CUT_SCATTER_SHIFT 26
#define CUT_SCATTER_STEPS 64

static inline int32_t look_cell(int32_t paper, int32_t mark, int32_t shade) {
    return (paper * GROUND_MARKS + mark) * GROUND_SHADES + shade;
}

static inline int32_t sea_on_map(float above_sea_m) {
    const float shade = clampf(-above_sea_m * SEA_SHADES_PER_M, 0, GROUND_SHADES - 1);
    return look_cell(GROUND_SEA, MARK_CALM_SEA, (int32_t)shade);
}

static inline float cut_noise(int32_t code) {
    return (float)(code >> CUT_NOISE_SHIFT & (int32_t)CUT_NOISE_MAX) * (1 / CUT_NOISE_MAX);
}

/* 1 as long as a cell is not wider than that, then 2, 4 .. */
static inline float pattern_scale(const LookLattice *lattice, float finest_m_per_col) {
    float scale = 1;
    while (scale * finest_m_per_col < lattice->m_per_col * 0.999f) {
        scale *= 2;
    }
    return scale;
}
#endif
