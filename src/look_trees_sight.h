/* look_trees_sight: which trees and which parts of them the picture shows, themselves, in a canal, or
 * by their shadow. */
#ifndef LOOK_TREES_SIGHT_H
#define LOOK_TREES_SIGHT_H
#include "look_trees.h"

typedef struct { /* the edges of the picture */
    Vec3 eye, fwd, right, up;
    float across, over;             /* tangents of half the angles of view */
    float slack_across, slack_over; /* what a radius counts for at a slanted edge */
} TreeEdges;

TreeEdges tree_edges_of(const TreesSeen *seen);
bool tree_is_in_sight(const TreeEdges *edges, Vec3 middle, float radius_m);
bool tree_is_in_water(const TreesSeen *seen, const TreeEdges *edges, Vec3 middle, float radius_m);
/* near what the camera looks at, or nearer to it than reach_m */
bool tree_throws_shadow(const TreesSeen *seen, const Tree *tree, float reach_m);
/* 1, less of what is close before the lens */
float tree_free_of_lens(const TreesSeen *seen, Vec3 at, float radius_m);
/* so far from the eye it would be through the usual lens, to look as small */
float tree_looks_far_m(const TreesSeen *seen, Vec3 at);
#endif
