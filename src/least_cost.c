#include "least_cost.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define NEIGHBOURS 8
#define STRAIGHT_NEIGHBOURS 4

typedef struct {
    uint32_t cost;
    int32_t post;
} HeapEntry;

typedef struct {
    HeapEntry *entries;
    int32_t count;
} Heap;

typedef struct {
    const WayGround *ground;
    int32_t *from;
    uint32_t *cost;
    Heap heap;
} Search;

static const int32_t STEP_COL[NEIGHBOURS] = { 1, -1, 0, 0, 1, 1, -1, -1 };
static const int32_t STEP_ROW[NEIGHBOURS] = { 0, 0, 1, -1, 1, -1, 1, -1 };

static void relax_neighbours(Search *search, int32_t here);
static uint32_t step_cost(const WayGround *ground, int32_t here, int32_t there, bool is_aslant);
static void heap_push(Heap *heap, HeapEntry item);
static HeapEntry heap_pop(Heap *heap);
static bool entry_before(HeapEntry a, HeapEntry b);

bool least_cost_ways(const WayGround *ground, int32_t root, int32_t *out_from, uint32_t *out_cost) {
    const int32_t posts = ground->cols * ground->rows;
    /* at most one push for the root and eight per settled post */
    const size_t capacity = (size_t)NEIGHBOURS * (size_t)posts + 1;
    HeapEntry *entries = malloc(capacity * sizeof *entries);
    if (!entries) {
        fprintf(stderr, "least cost: cannot allocate the search of %d posts\n", posts);
        return false;
    }
    for (int32_t post = 0; post < posts; post++) {
        out_from[post] = WAY_NONE;
        out_cost[post] = WAY_NO_COST;
    }
    out_from[root] = root;
    out_cost[root] = 0;
    Search search = { .ground = ground,
                      .from = out_from,
                      .cost = out_cost,
                      .heap = { .entries = entries, .count = 0 } };
    if (ground->toll[root] != 0) {
        heap_push(&search.heap, (HeapEntry){ 0, root });
    }
    while (search.heap.count > 0) {
        const HeapEntry here = heap_pop(&search.heap);
        if (here.cost != search.cost[here.post]) {
            continue; /* lazy deletion: a cheaper way already superseded this entry */
        }
        relax_neighbours(&search, here.post);
    }
    free(entries);
    return true;
}

static void relax_neighbours(Search *search, int32_t here) {
    const WayGround *ground = search->ground;
    const int32_t col = here % ground->cols;
    const int32_t row = here / ground->cols;
    for (int32_t n = 0; n < NEIGHBOURS; n++) {
        const int32_t to_col = col + STEP_COL[n];
        const int32_t to_row = row + STEP_ROW[n];
        if (to_col < 0 || to_row < 0 || to_col >= ground->cols || to_row >= ground->rows) {
            continue;
        }
        const int32_t there = to_col + to_row * ground->cols;
        if (!ground->toll[there]) {
            continue;
        }
        const uint32_t step = step_cost(ground, here, there, n >= STRAIGHT_NEIGHBOURS);
        if (step == WAY_NO_COST) {
            continue;
        }
        const uint32_t next_cost = search->cost[here] + step;
        if (next_cost < search->cost[there]) {
            search->cost[there] = next_cost;
            search->from[there] = here;
            heap_push(&search->heap, (HeapEntry){ next_cost, there });
        }
    }
}

static uint32_t step_cost(const WayGround *ground, int32_t here, int32_t there, bool is_aslant) {
    const float run_m = is_aslant ? ground->spacing_m * WAY_DIAGONAL_M : ground->spacing_m;
    const float climb = fabsf(ground->height_m[there] - ground->height_m[here]) / run_m;
    if (climb > ground->max_climb) {
        return WAY_NO_COST;
    }
    const float easy = climb / ground->easy_climb;
    const int32_t length = is_aslant ? WAY_DIAGONAL : WAY_STRAIGHT;
    const int32_t toll_here = ground->toll[here];
    const int32_t toll_there = ground->toll[there];
    return (uint32_t)((float)((toll_here + toll_there) * length) * (1 + easy * easy) + 0.5f);
}

static void heap_push(Heap *heap, HeapEntry item) {
    int32_t slot = heap->count++;
    while (slot > 0) {
        const int32_t above = (slot - 1) / 2;
        if (!entry_before(item, heap->entries[above])) {
            break;
        }
        heap->entries[slot] = heap->entries[above];
        slot = above;
    }
    heap->entries[slot] = item;
}

static HeapEntry heap_pop(Heap *heap) {
    const HeapEntry lowest = heap->entries[0];
    const HeapEntry moved = heap->entries[--heap->count];
    int32_t slot = 0;
    for (int32_t below = 1; below < heap->count; below = 2 * slot + 1) {
        if (below + 1 < heap->count &&
            entry_before(heap->entries[below + 1], heap->entries[below])) {
            below++;
        }
        if (!entry_before(heap->entries[below], moved)) {
            break;
        }
        heap->entries[slot] = heap->entries[below];
        slot = below;
    }
    heap->entries[slot] = moved;
    return lowest;
}

/* ordered by cost, then by post number, so equal-cost ways pick the lower-numbered post */
static bool entry_before(HeapEntry a, HeapEntry b) {
    return a.cost < b.cost || (a.cost == b.cost && a.post < b.post);
}
