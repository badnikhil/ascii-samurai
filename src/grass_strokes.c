#include "grass_strokes.h"

#include <math.h>
#include <stdlib.h>

#define FOOT_BRIGHTNESS 0.45f /* of the tip's: light falls in from above */
#define BROAD_ABOVE 0.4f      /* blades wider than this are heavy strokes, the others hairs */
#define FLAT_COLS_PER_2_ROWS 9
#define FIXED_BITS 16  /* positions along a stroke: 1/65536 of a cell */
#define FULL_SHADE 256 /* shades are fixed point: this is 1 */

typedef struct { /* the glyphs of a piece */
    /* that climbs one row: 0 a column to the west, 1 straight up, 2 to the east */
    uint8_t climbs[3];
    uint8_t flat_middle, flat_low;
} StrokeGlyphs;
/* A flat piece takes the one of two lines from edge to edge that is nearer to it: in the middle of
 * the cell, or on its bottom edge. With one of them alone a meadow pressed flat turns into ruled
 * lines a row apart. */
#define FLAT_MIDDLE GLYPH_BOX_H
#define FLAT_LOW ('_' - GLYPH_FIRST)
#define FLAT_LOW_FROM ((1 << FIXED_BITS) * 2 / 3) /* of a row, half way between the two */
#define HALF_A_CELL (GLYPH_BLOCK_1 + 3)           /* high */
static const StrokeGlyphs HAIR = { { '\\' - GLYPH_FIRST, '|' - GLYPH_FIRST, '/' - GLYPH_FIRST },
                                   FLAT_MIDDLE,
                                   FLAT_LOW };
static const StrokeGlyphs BROAD = {
    { GLYPH_STROKE_BACKSLASH, GLYPH_STROKE_BAR, GLYPH_STROKE_SLASH }, FLAT_MIDDLE, FLAT_LOW
};
static const StrokeGlyphs MAT = { { GLYPH_STROKE_BACKSLASH, GLYPH_STROKE_BAR, GLYPH_STROKE_SLASH },
                                  HALF_A_CELL,
                                  HALF_A_CELL };

/* The same blades as lines on the figure grid, positions in fixed-point cells. A line leaves its
 * foot upright and curves over: at s = 0 (foot) .. 1 (tip) it has climbed s of its height and gone
 * s * s of its way to the side. One that is kinked at its foot goes straight, s of its way. It is
 * walked in equal steps of s, so each piece differs from the one before it by the same amount,
 * twice the bend. */
typedef struct {
    int32_t pieces[BATCH_BLADES]; /* 0: not in the picture */
    int32_t col[BATCH_BLADES], row[BATCH_BLADES];
    int32_t piece_cols[BATCH_BLADES], piece_rows[BATCH_BLADES]; /* the first piece */
    int32_t bend_cols[BATCH_BLADES], bend_rows[BATCH_BLADES];
    float depth_m[BATCH_BLADES], piece_depth_m[BATCH_BLADES], bend_depth_m[BATCH_BLADES];
    int32_t shade_step[BATCH_BLADES];
} StrokeBatch;

typedef struct { /* cells, in fixed point */
    int32_t col, row;
} Fixed2;

static void lay_strokes(StrokeBatch *restrict strokes, const BladeBatch *restrict batch,
                        const ViewFrame *frame, const Grid *grid);
static void draw_stroke(Grid *grid, const BladeBatch *batch, const StrokeBatch *strokes, int32_t i);
static bool is_before(const Grid *grid, int32_t index, float depth_m, float through_m);
static int32_t fixed(float v);
static int32_t fixed_floor(int32_t v);
static uint8_t glyph_of_piece(const StrokeGlyphs *glyphs, Fixed2 piece, CellPos step,
                              int32_t row_part);
static Rgb shaded(Rgb colour, int32_t shade);

void grass_draw_strokes(const BladeBatch *batch, const ViewFrame *frame, Grid *grid) {
    StrokeBatch strokes;
    lay_strokes(&strokes, batch, frame, grid);
    for (int32_t i = 0; i < batch->count; i++) {
        if (strokes.pieces[i] > 0 && !batch->is_out[i]) {
            draw_stroke(grid, batch, &strokes, i);
        }
    }
}

/* So many pieces that none covers more than a row and a column: the bend is steepest at the tip,
 * where the line moves twice as fast to the side as on average. */
static void lay_strokes(StrokeBatch *restrict strokes, const BladeBatch *restrict batch,
                        const ViewFrame *frame, const Grid *grid) {
    const ViewFrame f = *frame;
    const float grid_cols = (float)grid->cols, grid_rows = (float)grid->rows;
    const int32_t count = batch->count;
    for (int32_t i = 0; i < count; i++) {
        const float tip_up = batch->tip_up[i];
        const ScreenPos foot =
            view_project(&f, (Vec3){ batch->foot_x[i], batch->foot_y[i], batch->ground_m[i] });
        const float col = foot.col * FINE_SCALE, row = foot.row * FINE_SCALE;
        const float bend_cols = batch->tip_east[i] * f.cpm * FINE_SCALE;
        const float bend_rows = -batch->tip_north[i] * f.row_per_y_m * FINE_SCALE;
        const float climb_rows = -tip_up * f.row_per_z_m * FINE_SCALE;
        const float climb_depth_m = tip_up * f.depth_per_z_m;

        const float straight = batch->straight[i], curved = 1 - straight;
        const float rows_at_foot = fabsf(climb_rows + straight * bend_rows);
        const float rows_at_tip = fabsf(climb_rows + (1 + curved) * bend_rows);
        const float cols = (1 + curved) * fabsf(bend_cols);
        const float rows = rows_at_foot > rows_at_tip ? rows_at_foot : rows_at_tip;
        const int32_t pieces = 1 + (int32_t)(rows > cols ? rows : cols);
        const float per_piece = 1.0f / (float)pieces, per_piece_sq = per_piece * per_piece;

        const float reach_cols = fabsf(bend_cols);
        const float reach_rows = fabsf(climb_rows) + fabsf(bend_rows);
        const int32_t is_in_picture = (col + reach_cols >= 0) & (col - reach_cols < grid_cols) &
                                      (row + reach_rows >= 0) & (row - reach_rows < grid_rows);
        strokes->pieces[i] = is_in_picture ? pieces : 0;
        strokes->col[i] = fixed(col);
        strokes->row[i] = fixed(row);
        const float bend = curved * per_piece_sq, first = straight * per_piece + bend;
        strokes->bend_cols[i] = fixed(bend_cols * bend);
        strokes->bend_rows[i] = fixed(bend_rows * bend);
        strokes->piece_cols[i] = fixed(bend_cols * first);
        strokes->piece_rows[i] = fixed(climb_rows * per_piece + bend_rows * first);
        strokes->depth_m[i] = foot.depth_m;
        strokes->bend_depth_m[i] = batch->tip_north[i] * bend;
        strokes->piece_depth_m[i] = climb_depth_m * per_piece + batch->tip_north[i] * first;
        strokes->shade_step[i] = (int32_t)((1 - FOOT_BRIGHTNESS) * FULL_SHADE * per_piece);
    }
}

/* One glyph per piece, darker towards the foot. A figure cell takes it when nothing nearer is
 * there. */
static void draw_stroke(Grid *grid, const BladeBatch *batch, const StrokeBatch *strokes,
                        int32_t i) {
    const StrokeGlyphs *glyphs = batch->is_mat[i]                ? &MAT
                                 : batch->width[i] > BROAD_ABOVE ? &BROAD
                                                                 : &HAIR;
    const Rgb colour = rgb_scaled(batch->look[i]->colour, batch->brightness[i]);
    const uint8_t flags = batch->flags[i];
    const Fixed2 bend = { strokes->bend_cols[i], strokes->bend_rows[i] };
    const float bend_depth_m = strokes->bend_depth_m[i], through_m = batch->seen_through_m[i];
    Fixed2 at = { strokes->col[i], strokes->row[i] };
    Fixed2 piece = { strokes->piece_cols[i], strokes->piece_rows[i] };
    float piece_depth_m = strokes->piece_depth_m[i];
    float depth_m = strokes->depth_m[i] + piece_depth_m * 0.5f;
    int32_t shade = (int32_t)(FOOT_BRIGHTNESS * FULL_SHADE) + strokes->shade_step[i] / 2;
    for (int32_t left = strokes->pieces[i]; left > 0; left--) {
        const Fixed2 end = { at.col + piece.col, at.row + piece.row };
        const Fixed2 middle = { at.col + piece.col / 2, at.row + piece.row / 2 };
        const CellPos cell = { fixed_floor(middle.col), fixed_floor(middle.row) };
        const int32_t index = cell.col + cell.row * grid->cols;
        if (grid_contains(grid, cell) && is_before(grid, index, depth_m, through_m) &&
            (!(flags & CELL_GHOST) || view_ghost_keeps(cell))) {
            const CellPos step = { fixed_floor(end.col) - fixed_floor(at.col),
                                   fixed_floor(end.row) - fixed_floor(at.row) };
            const int32_t row_part = middle.row & ((1 << FIXED_BITS) - 1);
            const uint8_t glyph = glyph_of_piece(glyphs, piece, step, row_part);
            grid->cells[index] = cell_glyph(glyph, shaded(colour, shade));
            grid->depth_m[index] = depth_m;
            grid->flags[index] = flags;
        }
        at = end;
        piece.col += 2 * bend.col;
        piece.row += 2 * bend.row;
        piece_depth_m += 2 * bend_depth_m;
        depth_m += piece_depth_m - bend_depth_m;
        shade += strokes->shade_step[i];
    }
}

/* A piece at this depth is seen in the cell: also through what is thin and stands no more than
 * through_m before it, but not through earth or a stone. */
static bool is_before(const Grid *grid, int32_t index, float depth_m, float through_m) {
    return depth_m < grid->depth_m[index] ||
           (depth_m - through_m < grid->depth_m[index] && (grid->flags[index] & CELL_SOLID) == 0);
}

static int32_t fixed(float v) {
    return (int32_t)(v * (float)(1 << FIXED_BITS));
}

/* gcc shifts a negative number arithmetically, so this rounds down on both sides of 0 */
static int32_t fixed_floor(int32_t v) {
    return v >> FIXED_BITS;
}

/* A slight lean is a run of uprights with a slant wherever the line changes column, and one that is
 * nearly flat is a run of flat strokes with a slant wherever it changes row, so it stays joined.
 * piece: what it covers; step: from the cell of its start to the cell of its end; row_part: how far
 * down the cell its middle is, in fixed point. */
static uint8_t glyph_of_piece(const StrokeGlyphs *glyphs, Fixed2 piece, CellPos step,
                              int32_t row_part) {
    const bool is_flat = 2 * abs(piece.col) > FLAT_COLS_PER_2_ROWS * abs(piece.row);
    if (is_flat && step.row == 0) {
        return row_part < FLAT_LOW_FROM ? glyphs->flat_middle : glyphs->flat_low;
    }
    const int32_t across = is_flat ? (piece.col > 0 ? 1 : -1) : (step.col > 0) - (step.col < 0);
    return glyphs->climbs[1 + (piece.row > 0 ? -across : across)]; /* row > 0: it bends down */
}

static Rgb shaded(Rgb colour, int32_t shade) {
    return (Rgb){ (uint8_t)((uint32_t)(colour.r * shade) / FULL_SHADE),
                  (uint8_t)((uint32_t)(colour.g * shade) / FULL_SHADE),
                  (uint8_t)((uint32_t)(colour.b * shade) / FULL_SHADE) };
}
