/* ground_sheet: what a view works out for every cell of ground in sight, kept from frame to frame:
 * from above the height and the look, for the cut of the side view its pattern. A cell of a view is
 * a cell of the world, so while the camera moves only the rows and columns that come into sight
 * have to be worked out. A new zoom or a changed ground starts a sheet afresh. It holds nothing
 * that could not be made again: the picture is the same with a new one.
 * PERF: the view from above on bare rock 1.5 ms when everything is worked out, 0.3 ms running. */
#ifndef GROUND_SHEET_H
#define GROUND_SHEET_H
#include <stdbool.h>
#include <stdint.h>

#include "biomes.h"
#include "ground_look.h"
#include "must_check.h"

typedef struct { /* cells of the world, see LookLattice; col1 and row1 are the first outside */
    int32_t col0, row0, col1, row1;
} SheetRect;

typedef struct { /* what the cells depend on besides their place; the cut on the lattice alone */
    LookLattice lattice;
    const float *height;
    const uint16_t *catchment;
    const uint8_t *biome;
    uint32_t posts_hash, biomes_hash;
    float sea_level_m;
} SheetSource;

typedef struct {
    int32_t cols, rows; /* powers of two: cell (col, row) is kept at (col % cols, row % rows) */
    float *height_m;    /* not in the sheet of a cut */
    uint32_t *code;     /* LookCode, or CutCode */
    SheetSource source;
    SheetRect known; /* the cells that are right for `source` */
} GroundSheet;

/* What a point of the ground is made of, for ground_material_at: the same as the cells of the view
 * from above get, without the frays of their borders. `bits`: see biomes_spot. For whoever draws
 * the ground another way; not inline, so not for each cell in each frame. */
GroundPlace ground_place_at(MappedLand land, Vec2 at_m, uint32_t bits);

MUST_CHECK bool ground_sheet_init(GroundSheet *sheet, int32_t screen_cols);
void ground_sheet_free(GroundSheet *sheet); /* safe on a zeroed one */

#define GROUND_SHEET_ROWS 512 /* the most rows a rect may have */

/* These make sure that the cells of `rect` are there, at most screen_cols + 2 columns: in a sheet
 * of the ground from above, and in one of the cut. */
void ground_sheet_cover(GroundSheet *sheet, MappedLand land, const LookLattice *lattice,
                        SheetRect rect);
void ground_sheet_cover_cut(GroundSheet *sheet, const LookLattice *lattice, SheetRect rect);

/* where a covered cell is, in both arrays; the cells east of it follow up to the array's edge */
static inline int32_t ground_sheet_index(const GroundSheet *sheet, int32_t col, int32_t row) {
    return (col & (sheet->cols - 1)) + (row & (sheet->rows - 1)) * sheet->cols;
}

/* how many of `wanted` cells from `col` on lie side by side in the arrays, and in one span */
static inline int32_t ground_sheet_run(const GroundSheet *sheet, int32_t col, int32_t wanted) {
    const int32_t to_edge = sheet->cols - (col & (sheet->cols - 1));
    const int32_t run = wanted < to_edge ? wanted : to_edge;
    return run < GROUND_LOOK_COLS ? run : GROUND_LOOK_COLS;
}
#endif
