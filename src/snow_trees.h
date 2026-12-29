/* snow_trees: the snow on the boughs of trees that keep their needles or leaves. What falls lies on
 * all of them alike, until a crown is full; what a tree has thrown off is kept for each. A bough
 * throws its load off whole: which ones have done so follows from how bare the tree is. */
#ifndef SNOW_TREES_H
#define SNOW_TREES_H
#include "bell_ring.h"
#include "must_check.h"
#include "snow_air.h"
#include "trees.h"
#include "wood.h"

typedef struct {
    float bare, was_bare; /* 0..1 of its boughs, since `step` and before */
    double filled_m;      /* Snow.filled_m then: new snow closes it again */
    uint32_t step;        /* of SnowTrees; 0: never */
    bool is_cut;          /* the blow that felled it has shaken it */
} TreeSnow;

typedef struct {
    TreeSnow *all; /* owned; as Trees.items */
    uint32_t step, begins;
    uint32_t heard_notch, heard_arrow; /* Wood.notched and Arrows.knocked by then */
} SnowTrees;

MUST_CHECK bool snow_trees_init(SnowTrees *on, int32_t capacity);
void snow_trees_shutdown(SnowTrees *on);

typedef struct {
    const Trees *trees;
    const Wood *wood; /* those that were felled */
    const struct Arrows *arrows;
    const Terrain *terrain;
    const WindField *wind;
    const BellRing *bell; /* its ring shakes them too */
    Snow *snow;
    SnowAir *air;
    Vec2 centre_m;
    int32_t day_of_year;
} SnowTreesAround;
void snow_trees_step(SnowTrees *on, const SnowTreesAround *around);

/* For the picture. How much lies on each bough, 0..1, as long as it is not thrown off; */
float snow_trees_full(const Snow *snow);
/* 0..1 of its boughs are bare now */
float snow_trees_bare(const TreeSnow *tree, const Snow *snow);
/* and what is left on one of them, by a number of its own, 0..1 */
static inline float snow_on_bough(float bare, float own) {
    return 1 - smoothf(own - 0.04f, own + 0.04f, bare * 1.08f - 0.04f);
}
#endif
