/* least_cost: the cheapest ways on foot over a grid of heights, from one post to every other
 * (Dijkstra 1959). What a step costs is a whole number, so the same ground gives the same ways on
 * every machine. Runs at start-up only. */
#ifndef LEAST_COST_H
#define LEAST_COST_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"

#define WAY_NONE (-1)              /* no way leads there */
#define WAY_NO_COST UINT32_MAX     /* its cost then */
#define WAY_STRAIGHT 5             /* the length of a step to one of the four nearest posts, */
#define WAY_DIAGONAL 7             /* and to one of the other four */
#define WAY_DIAGONAL_M 1.41421356f /* the same in spacings, for the climb */

typedef struct { /* borrowed, row-major: post = col + row * cols */
    int32_t cols, rows;
    float spacing_m; /* from one post to the next */
    const float *height_m;
    const uint8_t *toll; /* what a stretch of level ground costs at each post; 0: closed */
    float max_climb;     /* the steepest step there is, rise over run, up or down */
    float easy_climb;    /* a step as steep as this costs twice as much as a level one */
} WayGround;

/* A step costs, rounded to the nearest whole number,
 *     (toll here + toll there) * its length * (1 + (climb / easy_climb)^2),
 * and is not possible to or from a closed post, off the grid, or steeper than max_climb.
 * Sets, for each post, out_from: the post before it on the cheapest way from root (root itself for
 * root, WAY_NONE where no way leads), and out_cost: what that way costs (0, WAY_NO_COST).
 * Of two equally cheap ways the post before is the one that is cheaper to reach itself, then the
 * one with the lower number. A closed root reaches only itself. False (with a message) when the
 * memory for the search is not there. */
MUST_CHECK bool least_cost_ways(const WayGround *ground, int32_t root, int32_t *out_from,
                                uint32_t *out_cost);
#endif
