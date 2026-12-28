/* tree_dress: what the leaves of a tree are like on a day of the year. */
#ifndef TREE_DRESS_H
#define TREE_DRESS_H
#include <stdbool.h>
#include <stdint.h>

#include "trees.h"

/* the brightest signs of a crown on a day of the year, and how much of its leaves it has, 0..1 */
typedef struct {
    Vec3 colour;
    float leaves;
    bool in_bloom; /* a cherry before its leaves */
} TreeDress;
TreeDress tree_dress(const Tree *tree, int32_t day_of_year);
#endif
