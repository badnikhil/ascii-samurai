/* grid: a rectangle of cells, each a glyph index (0 = black) with an RGB colour, row-major. The views write
 * it, the renderer uploads it as one RGBA8 texture. grid_put is inline because it is the per-cell write of
 * every view (PERF: topdown ground pass 0.72 -> see bench note in agent-docs/01-design.md). */
#ifndef GRID_H
#define GRID_H
#include <stdbool.h>
#include <stdint.h>

#define GLYPH_COUNT 95                  /* printable ASCII 32..126 */
#define GLYPH_FIRST 32
#define GLYPH_NONE 0                    /* the space glyph: the cell stays black */
#define MUST_CHECK __attribute__((warn_unused_result))

typedef struct { uint8_t r, g, b; } Rgb;
typedef struct { uint8_t glyph, r, g, b; } Cell;          /* the texel layout: do not reorder */
typedef struct { int32_t col, row; } CellPos;
typedef struct { int32_t cols, rows; Cell *cells; } Grid;  /* cells owned by the grid, rows * cols */

MUST_CHECK bool grid_init(Grid *g, int32_t cols, int32_t rows);
void grid_free(Grid *g);
void grid_clear(Grid *g);
void grid_text(Grid *g, CellPos at, const char *text, Rgb colour);   /* clipped at the right edge */
uint32_t grid_hash(const Grid *g);                                    /* FNV-1a: the determinism check */

static inline Cell cell_of(char ch, Rgb colour) {
    bool printable = ch >= GLYPH_FIRST && ch < GLYPH_FIRST + GLYPH_COUNT;
    uint8_t glyph = printable ? (uint8_t)(ch - GLYPH_FIRST) : GLYPH_NONE;
    return (Cell){ glyph, colour.r, colour.g, colour.b };
}

static inline bool grid_contains(const Grid *g, CellPos at) {
    return at.col >= 0 && at.row >= 0 && at.col < g->cols && at.row < g->rows;
}

static inline void grid_put(Grid *g, CellPos at, Cell cell) {
    if (grid_contains(g, at)) {
        g->cells[at.col + at.row * g->cols] = cell;
    }
}
#endif
