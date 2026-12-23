/* cell_grid: which items lie near a place. A spatial hash of 2 m cells over the ground plane;
 * an item is a small number whose rectangle its owner states, and it is listed in every cell
 * that rectangle touches. The table wraps every CELL_GRID_SIDE cells (128 m), so two places can
 * share a slot only that far apart, and each entry names its real cell.
 *
 *     CellWalk walk = cell_walk(&grid, box);
 *     for (int32_t item; (item = cell_walk_next(&walk)) != CELL_GRID_NONE;) { ... }
 *
 * visits every item whose cells overlap the box, each once, in no particular order: whoever
 * needs an order that does not depend on the past sorts. */
#ifndef CELL_GRID_H
#define CELL_GRID_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"
#include "vec.h"

#define CELL_GRID_M 2.0f
#define CELL_GRID_SIDE 64 /* a power of two */
#define CELL_GRID_NONE (-1)

typedef struct { /* inclusive; x1 < x0 holds no cell */
    int32_t x0, y0, x1, y1;
} CellSpan;

typedef struct {
    int32_t cx, cy, item, next;
} CellEntry;

typedef struct {
    int32_t *first;  /* per slot of the table: its first entry */
    CellSpan *boxes; /* per item: the cells it is listed in */
    CellEntry *entries;
    void *storage; /* the one allocation behind the arrays */
    int32_t free_entry, free_count;
} CellGrid;

typedef struct {
    const CellGrid *grid;
    CellSpan box;
    int32_t cx, cy, entry;
} CellWalk;

MUST_CHECK bool cell_grid_init(CellGrid *g, int32_t items, int32_t entries);
void cell_grid_shutdown(CellGrid *g); /* safe on a zeroed grid */
/* Lists the item in the cells of `box` instead of where it was. False when the entries run out:
 * then it is listed nowhere. */
bool cell_grid_move(CellGrid *g, int32_t item, CellSpan box);
void cell_grid_remove(CellGrid *g, int32_t item);

/* the cells touched by the rectangle from (x0, y0) to (x1, y1), metres */
static inline CellSpan cell_span(float x0, float y0, float x1, float y1) {
    const float per_m = 1 / CELL_GRID_M;
    return (CellSpan){ floor_to_i32(x0 * per_m), floor_to_i32(y0 * per_m), floor_to_i32(x1 * per_m),
                       floor_to_i32(y1 * per_m) };
}

static inline bool cell_span_equal(CellSpan a, CellSpan b) {
    return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1;
}

static inline int32_t cell_slot(int32_t cx, int32_t cy) {
    const uint32_t mask = CELL_GRID_SIDE - 1;
    return (int32_t)(((uint32_t)cx & mask) + ((uint32_t)cy & mask) * CELL_GRID_SIDE);
}

static inline CellWalk cell_walk(const CellGrid *g, CellSpan box) {
    return (CellWalk){ g, box, box.x0 - 1, box.y0, CELL_GRID_NONE };
}

/* inline: asked per body and step. Of the cells an item shares with the box only the first
 * reports it. */
static inline int32_t cell_walk_next(CellWalk *w) {
    for (;;) {
        while (w->entry == CELL_GRID_NONE) {
            if (++w->cx > w->box.x1) {
                w->cx = w->box.x0;
                w->cy++;
            }
            if (w->cy > w->box.y1 || w->cx > w->box.x1) {
                return CELL_GRID_NONE;
            }
            w->entry = w->grid->first[cell_slot(w->cx, w->cy)];
        }
        const CellEntry *e = &w->grid->entries[w->entry];
        w->entry = e->next;
        if (e->cx == w->cx && e->cy == w->cy) {
            const CellSpan *item = &w->grid->boxes[e->item];
            bool first_x = w->cx == w->box.x0 || w->cx == item->x0;
            bool first_y = w->cy == w->box.y0 || w->cy == item->y0;
            if (first_x && first_y) {
                return e->item;
            }
        }
    }
}
#endif
