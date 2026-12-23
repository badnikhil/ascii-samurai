/* footways: where people have walked the island into paths. The cheapest ways on foot from one
 * place to every other, on a grid of 2 m: round what is steep, wet or closed, over a river once and
 * squarely, winding a little where nothing forces them. Used at start-up only. */
#ifndef FOOTWAYS_H
#define FOOTWAYS_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"
#include "terrain.h"
#include "vec.h"

#define FOOTWAY_MAX_CLIMB 0.33f /* rise over run along a path, 18 degrees */
#define FOOTWAY_MOST_POINTS 2048

typedef struct {
    uint32_t seed; /* of how the paths wind */
    Vec2 pond_m;   /* paths go round it, if they do not lead to it */
    float pond_radius_m;
    Vec2 ford_m; /* there a river is as easy to cross as a meadow */
} FootwayPlan;

typedef struct {
    int32_t cols, rows; /* nodes, FOOTWAY_NODE_M apart, the first on the terrain's first post */
    float *height_m;
    uint8_t *toll;
} FootwayGround;

typedef struct { /* all ways from one place */
    const FootwayGround *ground;
    int32_t *from;
    uint32_t *cost;
} Footways;

/* false (with a message) when the memory is not there */
MUST_CHECK bool footway_ground_init(FootwayGround *ground, const Terrain *t,
                                    const FootwayPlan *plan);
void footway_ground_free(FootwayGround *ground); /* safe on a zeroed one */

MUST_CHECK bool footways_find(Footways *ways, const FootwayGround *ground, Vec2 root_m);
void footways_free(Footways *ways); /* safe on a zeroed one */

/* what the way there costs, in metres of level meadow; infinite where none leads */
float footways_cost_m(const Footways *ways, Vec2 to_m);
/* The path from `to_m` back to the root, points about 2 m apart with the corners rounded; returns
 * how many, 0 where no way leads. */
int32_t footways_line(const Footways *ways, Vec2 to_m, Vec2 out_line[FOOTWAY_MOST_POINTS]);
#endif
