#include "ground_sea.h"

#include <math.h>

#include "ground_code.h"
#include "row_clones.h"

#define WAVE_LOOP_S 64
#define SWAY_SHADES 2.5f /* by which the light in the water moves up and down */
#define FOAM_M 0.022f    /* water shallower than this */
#define SURF_M 0.05f
#define EDGE_M 0.10f
#define GLINT_STEPS 2 /* of the scatter: that share of the water glints */

static float smooth_wave(float cycles);

float ground_wave_s(const SimClock *clock, float alpha) {
    return ((float)(clock->step % (WAVE_LOOP_S * SIM_HZ)) + alpha) * SIM_DT_S;
}

/* Two trains of waves. The large one shows its crests, a line that wanders through its cells from
 * low to high, where the swell of two slow waves lifts it; the small one glints in the troughs.
 * All of them run a whole number of times in WAVE_LOOP_S. The numbers in here are waves per metre
 * to the east and to the north, and per loop. */
ROW_CLONES void ground_look_waves(const LookLattice *lattice, float wave_s, LookSpan span,
                                  const LookCode *codes, int32_t *out_cells) {
    LookCode any = 0;
    for (int32_t i = 0; i < span.count; i++) {
        any |= codes[i];
        out_cells[i] = (int32_t)codes[i];
    }
    if (!(any & GROUND_TIDAL)) {
        return;
    }
    const float per_scale = 1 / pattern_scale(lattice, FINE_M_PER_COL), loop = wave_s / WAVE_LOOP_S;
    const float y = look_y(lattice, span.row) * per_scale;
    for (int32_t i = 0; i < span.count; i++) {
        const int32_t code = (int32_t)codes[i], units = code & ((1 << TIDAL_HEIGHT_BITS) - 1);
        const float x = look_x(lattice, span.col + i) * per_scale;
        const float noise =
            (float)(code >> TIDAL_NOISE_SHIFT & (int32_t)TIDAL_NOISE_MAX) * (1 / TIDAL_NOISE_MAX);
        const int32_t dry_shade = code >> TIDAL_HEIGHT_BITS & (GROUND_SHADES - 1);
        const float swash = smooth_wave(8 * loop + 0.8f * noise + 0.07f * x);
        const float depth_m = (float)units * (1 / TIDAL_UNITS_PER_M) - SWASH_M * (1 + swash);

        const float train = 0.80f * y - 0.13f * x + 16 * loop + 1.5f * noise;
        const float small_train = 1.35f * y + 0.45f * x + 21 * loop - 1.2f * noise;
        const float swell = smooth_wave(0.10f * y + 0.16f * x - 5 * loop + 1.3f * noise) +
                            0.7f * smooth_wave(-0.21f * y + 0.07f * x + 4 * loop);
        const float phase = train - (float)floor_to_i32(train);
        const float small_phase = small_train - (float)floor_to_i32(small_train);
        const float from_crest = phase > 0.5f ? phase - 1 : phase; /* -0.5 .. 0.5 waves north */
        const int32_t up_in_cell = 1 - (from_crest > 0.033f) + (from_crest < -0.033f);
        const int32_t crest = (swell > 0.75f ? MARK_BRIGHT_CREST : MARK_CREST) + up_in_cell;
        int32_t mark = (int32_t)(phase * 4);
        mark = (small_phase < 0.17f) & (fabsf(swell + 0.4f) < 0.5f) ? MARK_WAVELET : mark;
        mark = (fabsf(from_crest) < 0.1f) & (swell > 0.1f) ? crest : mark;
        const int32_t shallow = (depth_m < EDGE_M) + (depth_m < SURF_M) + (depth_m < FOAM_M);
        mark = shallow > 0 ? MARK_EDGE - 1 + shallow : mark;
        const float shade = clampf(depth_m * SEA_SHADES_PER_M, 0, GROUND_SHADES - 1);
        const int32_t sea = look_cell(GROUND_SEA, mark, (int32_t)shade);
        const int32_t tidal = depth_m > 0 ? sea : look_cell(GROUND_WET_SAND, MARK_PLAIN, dry_shade);
        out_cells[i] = code & (int32_t)GROUND_TIDAL ? tidal : code;
    }
}

ROW_CLONES void ground_section_sea(const LookLattice *lattice, float wave_s, LookSpan span,
                                   CutRow row, int32_t *cells) {
    const float *restrict deep = row.deep_m;
    const CutCode *restrict codes = row.codes;
    int32_t *restrict out = cells;
    const float loop = wave_s / WAVE_LOOP_S;
    const float down = 0.4f * (float)span.row * lattice->m_per_row;
    for (int32_t i = 0; i < span.count; i++) {
        const int32_t code = (int32_t)codes[i];
        const float x = look_x(lattice, span.col + i), deep_m = deep[i];
        const float sway = smooth_wave(0.05f * x + down + 2 * cut_noise(code) - 6 * loop);
        const int32_t is_glint =
            (sway > 0.4f) & ((code >> CUT_SCATTER_SHIFT & (CUT_SCATTER_STEPS - 1)) < GLINT_STEPS);
        const int32_t mark = is_glint ? MARK_WAVELET : MARK_CALM_SEA;
        const float shade = deep_m * SEA_SHADES_PER_M + (1 - sway) * SWAY_SHADES;
        const int32_t cell =
            look_cell(GROUND_SEA, mark, (int32_t)clampf(shade, 0, GROUND_SHADES - 1));
        out[i] = deep_m > 0 ? cell : out[i];
    }
}

void ground_section_waves(const LookLattice *lattice, float wave_s, LookSpan span, CutRow row,
                          int32_t *cells) {
    const float loop = wave_s / WAVE_LOOP_S;
    for (int32_t i = 0; i < span.count; i++) {
        const float x = look_x(lattice, span.col + i);
        const float swell = smooth_wave(0.21f * x - 9 * loop) + smooth_wave(0.34f * x + 7 * loop);
        const int32_t crest = (swell > 0 ? MARK_BRIGHT_CREST : MARK_CREST) + 1;
        cells[i] = row.deep_m[i] > 0 ? look_cell(GROUND_SEA, crest, 0) : cells[i];
    }
}

Rgb ground_sea_colour(const GroundPalette *palette, float deep_m) {
    const float shade = clampf(deep_m * SEA_SHADES_PER_M, 0, GROUND_SHADES - 1);
    const FlaggedCell water = palette->cells[look_cell(GROUND_SEA, MARK_CALM_SEA, (int32_t)shade)];
    const float part = (float)(water.flags >> CELL_PAPER_SHIFT) / CELL_PAPER_STEPS;
    const Rgb ink = { water.cell.r, water.cell.g, water.cell.b };
    return rgb_scaled(ink, powf(part, 2 / 2.2f));
}

/* about cos(2 pi cycles) */
static float smooth_wave(float cycles) {
    const float part = cycles - (float)floor_to_i32(cycles), t = fabsf(2 * part - 1);
    return 2 * t * t * (3 - 2 * t) - 1;
}
