/* grid: a rectangle of cells, each a glyph index (0 = black) with an RGB colour, row-major. The
 * views write it, the renderer uploads the cells (and the flags) as textures. A grid made with
 * grid_init_with_depth also carries two parallel planes, a depth per cell (smaller = nearer the
 * camera) and a byte of flags, so layers can be drawn in any order: the nearer write wins. The
 * writes are inline because they are the per-cell work of every view (PERF: cross-file grid_put
 * cost the topdown ground pass 0.72 ms against 0.46 ms inlined, make bench, 2026-12-23). */
#ifndef GRID_H
#define GRID_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"

#define GLYPH_COUNT 113      /* 95 printable ASCII + the glyphs below */
#define GLYPH_ASCII_COUNT 95 /* glyph index = character code - GLYPH_FIRST */
#define GLYPH_FIRST 32
#define GLYPH_NONE 0    /* the space glyph: the cell stays black (transparent in an overlay) */
#define GLYPH_PLATE 255 /* overlay only: no ink (its colour is not used), just the plate */

/* A sky grid (written by sky_put, sky_view.h) has no flags: the byte says where its glyph begins,
 * in sixths x of the cell's width and twelfths y of its height, a pixel each in 6x12 cells. So what
 * drifts across the sky glides instead of jumping from cell to cell. The byte is
 * place * SKY_STEPS + y * SKY_STEPS_X + x; the place says which cell x and y are in: 0 this one, 1
 * the one to the right, 2 the one below. The fourth place, right and below, has no room in the
 * byte: it is place 0 with SKY_DIAGONAL added to the glyph. So four glyphs can begin in one cell.
 */
#define SKY_STEPS_X 6
#define SKY_STEPS_Y 12
#define SKY_STEPS 72 /* SKY_STEPS_X * SKY_STEPS_Y, a plain number for the shader's text */
#define SKY_PLACES 4
#define SKY_DIAGONAL 128           /* above every glyph; GLYPH_REACHED stays apart */
#if GLYPH_COUNT > SKY_DIAGONAL - 1 /* the last one with the bit added must not be GLYPH_REACHED */
#error "the glyph numbers do not leave SKY_DIAGONAL free"
#endif
/* sky only: no glyph of its own, but a neighbour's lies over the cell */
#define GLYPH_REACHED 255

/* baked after ASCII by tools/bake_atlas.py, in this order */
enum {
    GLYPH_BOX_H = GLYPH_ASCII_COUNT,   /* ─ */
    GLYPH_BOX_V,                       /* │ */
    GLYPH_BOX_TL,                      /* ┌ */
    GLYPH_BOX_TR,                      /* ┐ */
    GLYPH_BOX_BL,                      /* └ */
    GLYPH_BOX_BR,                      /* ┘ */
    GLYPH_BLOCK_1,                     /* ▁ one eighth, then ▂ ▃ ▄ ▅ ▆ ▇ */
    GLYPH_BLOCK_8 = GLYPH_BLOCK_1 + 7, /* █ full */
    GLYPH_STROKE_BAR,                  /* | / \ heavy and from edge to edge: long thin things */
    GLYPH_STROKE_SLASH,
    GLYPH_STROKE_BACKSLASH,
    GLYPH_PAPER /* no ink: ground that shows nothing but its paper (CELL_PAPER) */
};

#define CELL_ASPECT 2.0f /* a cell is twice as tall as wide: rows per metre = cells / 2 */

/* Depth of a cell nothing was drawn in. Every byte of this float is DEPTH_FAR_BYTE, so the plane
 * clears with one memset (PERF: 6 us for both view grids against 35 us for a float loop). */
#define DEPTH_FAR_M 3.3961514e38f
#define DEPTH_FAR_BYTE 0x7f

/* The bits of a cell's flags; a new one arrives with the first system that reads it. No flag is
 * right for anything thin in the light of the world: grass, rain, a branch, a star's twinkle by day
 * all let what is behind them show between their strokes. */
#define CELL_GHOST 0x01 /* a see-through stand-in for something that would hide the focus */
/* Earth, a wall, a body: the cell is filled round the ink, so no sky shows through it. It stays
 * so when something thin is drawn in front. */
#define CELL_SOLID 0x02
/* Gives its own light (a flame, a lantern): its colour goes to the screen as it is, at any hour.
 * What shines in the sky is in ViewOut.sky instead, which only adds light. */
#define CELL_EMISSIVE 0x04
/* The upper bits: the paper round the ink of a solid cell, as cell_paper(step). 0 is the plain dark
 * earth. Step n has the ink's own colour at (n / CELL_PAPER_STEPS)^2 of its light. */
#define CELL_PAPER_SHIFT 3
#define CELL_PAPER_STEPS 32
#define CELL_PAPER (0xff & ~((1 << CELL_PAPER_SHIFT) - 1))

typedef struct {
    uint8_t r, g, b;
} Rgb;
typedef struct {
    uint8_t glyph, r, g, b;
} Cell; /* the texel layout: do not reorder */
typedef struct {
    int32_t col, row;
} CellPos;
typedef struct {
    Cell cell;
    uint8_t flags; /* CELL_* bits */
} FlaggedCell;
typedef struct {
    int32_t cols, rows;
    Cell *cells;
    float *depth_m; /* NULL in a grid without depth */
    uint8_t *flags; /* NULL in a grid without depth */
} Grid;             /* planes owned by the grid, rows * cols each */

MUST_CHECK bool grid_init(Grid *g, int32_t cols, int32_t rows); /* cells only: overlays, text */
MUST_CHECK bool grid_init_with_depth(Grid *g, int32_t cols, int32_t rows);
void grid_free(Grid *g);
void grid_clear(Grid *g); /* black cells; depth DEPTH_FAR_M and no flags where the grid has them */
/* clipped at the right edge; a space leaves its cell as it is, so text can sit on a plate */
void grid_text(Grid *g, CellPos at, const char *text, Rgb colour);
uint32_t grid_hash(const Grid *g); /* FNV-1a: the determinism check */

static inline Cell cell_glyph(uint8_t glyph, Rgb colour) {
    return (Cell){ glyph, colour.r, colour.g, colour.b };
}

/* k in 0..1 */
static inline Rgb rgb_scaled(Rgb c, float k) {
    return (Rgb){ (uint8_t)((float)c.r * k), (uint8_t)((float)c.g * k), (uint8_t)((float)c.b * k) };
}

static inline Cell cell_of(char ch, Rgb colour) {
    bool printable = ch >= GLYPH_FIRST && ch < GLYPH_FIRST + GLYPH_ASCII_COUNT;
    uint8_t glyph = printable ? (uint8_t)(ch - GLYPH_FIRST) : GLYPH_NONE;
    return (Cell){ glyph, colour.r, colour.g, colour.b };
}

static inline uint8_t cell_paper(int32_t step) {
    return (uint8_t)(step << CELL_PAPER_SHIFT);
}

static inline bool grid_contains(const Grid *g, CellPos at) {
    return at.col >= 0 && at.row >= 0 && at.col < g->cols && at.row < g->rows;
}

/* unconditional, depth untouched: for text and overlays drawn after the depth-tested layers */
static inline void grid_put(Grid *g, CellPos at, Cell cell) {
    if (grid_contains(g, at)) {
        g->cells[at.col + at.row * g->cols] = cell;
    }
}

/* The nearer write wins, whatever the call order; needs a grid with depth. At equal depth the
 * first write stays: parts of one body that overlap need slightly different depths. */
static inline void grid_put_flagged(Grid *g, CellPos at, float depth_m, FlaggedCell flagged) {
    if (!grid_contains(g, at)) {
        return;
    }
    int32_t i = at.col + at.row * g->cols;
    if (depth_m < g->depth_m[i]) {
        g->cells[i] = flagged.cell;
        g->depth_m[i] = depth_m;
        g->flags[i] = (uint8_t)(flagged.flags | (g->flags[i] & CELL_SOLID));
    } else {
        g->flags[i] |= flagged.flags & CELL_SOLID;
    }
}

static inline void grid_put_depth(Grid *g, CellPos at, float depth_m, Cell cell) {
    grid_put_flagged(g, at, depth_m, (FlaggedCell){ cell, 0 });
}
#endif
