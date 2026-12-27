/* tree_shapes: what all trees of a world look like (tree_form.h), worked out once when they are
 * planted. */
#ifndef TREE_SHAPES_H
#define TREE_SHAPES_H
#include "must_check.h"
#include "tree_form.h"

typedef struct {
    int32_t *first_cloud, *first_wood; /* owned: of each tree, and one more */
    TreeCloud *clouds;                 /* owned */
    TreeWood *wood;                    /* owned */
    const Tree *made_from;             /* and for which trees */
    int32_t made_count;
} TreeShapes;

MUST_CHECK bool tree_shapes_make(TreeShapes *shapes, const Trees *trees); /* false: no memory */
void tree_shapes_free(TreeShapes *shapes); /* safe on a zeroed one */
#endif
