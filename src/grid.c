#include "grid.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FNV_OFFSET 2166136261u
#define FNV_PRIME 16777619u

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
    const uint8_t *bytes = (const uint8_t *)g->cells;
    size_t n = (size_t)g->cols * (size_t)g->rows * sizeof(Cell);
    uint32_t h = FNV_OFFSET;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ bytes[i]) * FNV_PRIME;
    }
    return h;
}
