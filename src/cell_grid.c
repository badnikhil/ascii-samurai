#include "cell_grid.h"

#include <assert.h>
#include <stdlib.h>

#define SLOTS (CELL_GRID_SIDE * CELL_GRID_SIDE)

static const CellSpan NO_CELLS = { 0, 0, -1, -1 };

static int64_t cells_in(CellSpan box);
static void link_entry(CellGrid *g, int32_t item, int32_t cx, int32_t cy);
static void unlink_entry(CellGrid *g, int32_t item, int32_t cx, int32_t cy);

bool cell_grid_init(CellGrid *g, int32_t items, int32_t entries) {
    *g = (CellGrid){ 0 };
    size_t boxes_bytes = (size_t)items * sizeof *g->boxes;
    size_t entries_bytes = (size_t)entries * sizeof *g->entries;
    g->storage = malloc(boxes_bytes + entries_bytes + SLOTS * sizeof *g->first);
    if (!g->storage) {
        return false;
    }
    g->boxes = g->storage;
    g->entries = (CellEntry *)(g->boxes + items);
    g->first = (int32_t *)(g->entries + entries);
    for (int32_t i = 0; i < items; i++) {
        g->boxes[i] = NO_CELLS;
    }
    for (int32_t i = 0; i < SLOTS; i++) {
        g->first[i] = CELL_GRID_NONE;
    }
    for (int32_t i = 0; i < entries; i++) {
        g->entries[i].next = i + 1 < entries ? i + 1 : CELL_GRID_NONE;
    }
    g->free_entry = entries > 0 ? 0 : CELL_GRID_NONE;
    g->free_count = entries;
    return true;
}

void cell_grid_shutdown(CellGrid *g) {
    free(g->storage);
    *g = (CellGrid){ 0 };
}

bool cell_grid_move(CellGrid *g, int32_t item, CellSpan box) {
    cell_grid_remove(g, item);
    if (cells_in(box) > g->free_count) {
        return false;
    }
    g->boxes[item] = box;
    for (int32_t cy = box.y0; cy <= box.y1; cy++) {
        for (int32_t cx = box.x0; cx <= box.x1; cx++) {
            link_entry(g, item, cx, cy);
        }
    }
    return true;
}

void cell_grid_remove(CellGrid *g, int32_t item) {
    CellSpan box = g->boxes[item];
    for (int32_t cy = box.y0; cy <= box.y1; cy++) {
        for (int32_t cx = box.x0; cx <= box.x1; cx++) {
            unlink_entry(g, item, cx, cy);
        }
    }
    g->boxes[item] = NO_CELLS;
}

static int64_t cells_in(CellSpan box) {
    return ((int64_t)box.x1 - box.x0 + 1) * ((int64_t)box.y1 - box.y0 + 1);
}

static void link_entry(CellGrid *g, int32_t item, int32_t cx, int32_t cy) {
    int32_t *first = &g->first[cell_slot(cx, cy)], e = g->free_entry;
    g->free_entry = g->entries[e].next;
    g->free_count--;
    g->entries[e] = (CellEntry){ cx, cy, item, *first };
    *first = e;
}

static void unlink_entry(CellGrid *g, int32_t item, int32_t cx, int32_t cy) {
    int32_t *link = &g->first[cell_slot(cx, cy)];
    for (;;) {
        assert(*link != CELL_GRID_NONE);
        CellEntry *e = &g->entries[*link];
        if (e->item == item && e->cx == cx && e->cy == cy) {
            int32_t freed = *link;
            *link = e->next;
            e->next = g->free_entry;
            g->free_entry = freed;
            g->free_count++;
            return;
        }
        link = &e->next;
    }
}
