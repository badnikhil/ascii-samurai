#include "grid.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fnv.h"

bool grid_init(Grid *g, int32_t cols, int32_t rows) {
    g->cols = cols;
    g->rows = rows;
    g->cells = calloc((size_t)cols * (size_t)rows, sizeof(Cell));
    if (!g->cells) {
        fprintf(stderr, "grid: cannot allocate %dx%d cells\n", cols, rows);
    }
    return g->cells != NULL;
}

void grid_free(Grid *g) {
    free(g->cells);
    g->cells = NULL;
    g->cols = 0;
    g->rows = 0;
}

void grid_clear(Grid *g) {
    memset(g->cells, 0, (size_t)g->cols * (size_t)g->rows * sizeof(Cell));
}

void grid_text(Grid *g, CellPos at, const char *text, Rgb colour) {
    for (; *text; text++, at.col++) {
        if (*text != ' ') {
            grid_put(g, at, cell_of(*text, colour));
        }
    }
}

uint32_t grid_hash(const Grid *g) {
    size_t size = (size_t)g->cols * (size_t)g->rows * sizeof(Cell);
    return fnv1a_bytes(FNV1A_OFFSET_BASIS, g->cells, size);
}
