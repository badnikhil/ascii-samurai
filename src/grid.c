#include "grid.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"

static size_t cell_count(const Grid *g);

bool grid_init(Grid *g, int32_t cols, int32_t rows) {
    *g = (Grid){ .cols = cols, .rows = rows };
    g->cells = calloc(cell_count(g), sizeof(Cell));
    if (!g->cells) {
        fprintf(stderr, "grid: cannot allocate %dx%d cells\n", cols, rows);
    }
    return g->cells != NULL;
}

bool grid_init_with_depth(Grid *g, int32_t cols, int32_t rows) {
    if (!grid_init(g, cols, rows)) {
        return false;
    }
    g->depth_m = malloc(cell_count(g) * sizeof(float));
    g->flags = malloc(cell_count(g));
    if (!g->depth_m || !g->flags) {
        fprintf(stderr, "grid: cannot allocate %dx%d depth and flag planes\n", cols, rows);
        grid_free(g);
        return false;
    }
    grid_clear(g);
    return true;
}

void grid_free(Grid *g) {
    free(g->cells);
    free(g->depth_m);
    free(g->flags);
    *g = (Grid){ 0 };
}

void grid_clear(Grid *g) {
    memset(g->cells, 0, cell_count(g) * sizeof(Cell));
    if (g->depth_m) {
        memset(g->depth_m, DEPTH_FAR_BYTE, cell_count(g) * sizeof(float));
        memset(g->flags, 0, cell_count(g));
    }
}

void grid_text(Grid *g, CellPos at, const char *text, Rgb colour) {
    for (; *text; text++, at.col++) {
        if (*text != ' ') {
            grid_put(g, at, cell_of(*text, colour));
        }
    }
}

uint32_t grid_hash(const Grid *g) {
    return fnv1a_bytes(FNV1A_OFFSET_BASIS, g->cells, cell_count(g) * sizeof(Cell));
}

static size_t cell_count(const Grid *g) {
    return (size_t)g->cols * (size_t)g->rows;
}
