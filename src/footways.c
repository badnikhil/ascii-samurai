#include "footways.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ground_material.h"
#include "land_survey.h"
#include "least_cost.h"
#include "noise.h"

#define NODE_M 2
#define EASY_CLIMB 0.15f /* costs twice the level way; people go up a hillside aslant for it */
#define LEVEL_TOLL 8.0f  /* on average, and the unit of the tolls below */
#define COST_PER_M (2 * LEVEL_TOLL * WAY_STRAIGHT / NODE_M)
#define DRY_M 0.3f         /* above the sea: the waves do not reach it */
#define CLOSED_SLOPE 0.55f /* near what her feet still hold on (hero.c): 29 degrees */
#define AWKWARD_SLOPE 0.2f /* ground that leans so costs twice the level toll, whatever way */
#define SAND_TOLL 1.3f     /* times */
#define RIVER_TOLL 7.0f    /* times, so that a path does not wade along a river */
#define POND_TOLL 12.0f    /* times */
#define FORD_REACH_M 5.0f
#define WIND_SIZE_M 22.0f /* easier and harder ground by turns, so that paths wind */
#define WIND_LEAST 0.25f  /* times; and up to WIND_LEAST + WIND_SPREAD, 1 on average */
#define WIND_SPREAD 1.5f
#define ROUND_REACH 4 /* points on either side that a corner is rounded over, */
#define ROUND_TIMES 2

static float toll_at(const Terrain *t, const FootwayPlan *plan, Vec2 at_m);
static int32_t node_at(const FootwayGround *ground, Vec2 at_m);
static void round_corners(Vec2 *line, int32_t count);

bool footway_ground_init(FootwayGround *ground, const Terrain *t, const FootwayPlan *plan) {
    const int32_t cols = t->posts_x / NODE_M, rows = t->posts_y / NODE_M, nodes = cols * rows;
    *ground = (FootwayGround){ .cols = cols,
                               .rows = rows,
                               .height_m = malloc((size_t)nodes * sizeof *ground->height_m),
                               .toll = malloc((size_t)nodes * sizeof *ground->toll) };
    if (!ground->height_m || !ground->toll) {
        fprintf(stderr, "footways: cannot allocate the ground of %d nodes\n", nodes);
        footway_ground_free(ground);
        return false;
    }
    for (int32_t node = 0; node < nodes; node++) {
        const int32_t x = node % cols * NODE_M, y = node / cols * NODE_M;
        const float toll = toll_at(t, plan, (Vec2){ (float)x, (float)y });
        ground->height_m[node] = t->height[x + y * t->posts_x];
        ground->toll[node] = toll > 0 ? (uint8_t)clampf(toll, 1, UINT8_MAX) : 0;
    }
    return true;
}

void footway_ground_free(FootwayGround *ground) {
    free(ground->height_m);
    free(ground->toll);
    *ground = (FootwayGround){ 0 };
}

/* at a post; 0: closed */
static float toll_at(const Terrain *t, const FootwayPlan *plan, Vec2 at_m) {
    const int32_t x = (int32_t)at_m.x, y = (int32_t)at_m.y, post = x + y * t->posts_x;
    const float above_sea_m = t->height[post] - t->sea_level_m, slope = terrain_post_slope(t, x, y);
    if (above_sea_m < DRY_M || slope > CLOSED_SLOPE) {
        return 0;
    }
    const float awkward = slope / AWKWARD_SLOPE;
    const float wind = noise2(at_m.x / WIND_SIZE_M, at_m.y / WIND_SIZE_M, plan->seed);
    float toll = LEVEL_TOLL * (1 + awkward * awkward) * (WIND_LEAST + WIND_SPREAD * wind);
    toll *= above_sea_m < GROUND_SHORE_M ? SAND_TOLL : 1;
    if (terrain_post_root_m(t, post) >= RIVER_ROOT_M / 2 &&
        vec2_len(vec2_sub(at_m, plan->ford_m)) > FORD_REACH_M) {
        toll *= RIVER_TOLL;
    }
    const bool in_pond = vec2_len(vec2_sub(at_m, plan->pond_m)) < plan->pond_radius_m;
    return in_pond ? toll * POND_TOLL : toll;
}

bool footways_find(Footways *ways, const FootwayGround *ground, Vec2 root_m) {
    const int32_t nodes = ground->cols * ground->rows;
    *ways = (Footways){ .ground = ground,
                        .from = malloc((size_t)nodes * sizeof *ways->from),
                        .cost = malloc((size_t)nodes * sizeof *ways->cost) };
    const WayGround grid = { .cols = ground->cols,
                             .rows = ground->rows,
                             .spacing_m = NODE_M,
                             .height_m = ground->height_m,
                             .toll = ground->toll,
                             .max_climb = FOOTWAY_MAX_CLIMB,
                             .easy_climb = EASY_CLIMB };
    if (!ways->from || !ways->cost) {
        fprintf(stderr, "footways: cannot allocate the ways over %d nodes\n", nodes);
    } else if (least_cost_ways(&grid, node_at(ground, root_m), ways->from, ways->cost)) {
        return true;
    }
    footways_free(ways);
    return false;
}

void footways_free(Footways *ways) {
    free(ways->from);
    free(ways->cost);
    *ways = (Footways){ 0 };
}

float footways_cost_m(const Footways *ways, Vec2 to_m) {
    const uint32_t cost = ways->cost[node_at(ways->ground, to_m)];
    return cost == WAY_NO_COST ? INFINITY : (float)cost / COST_PER_M;
}

int32_t footways_line(const Footways *ways, Vec2 to_m, Vec2 out_line[FOOTWAY_MOST_POINTS]) {
    int32_t node = node_at(ways->ground, to_m), count = 0;
    if (ways->from[node] == WAY_NONE) {
        return 0;
    }
    for (bool arrived = false; !arrived && count < FOOTWAY_MOST_POINTS; count++) {
        const int32_t cols = ways->ground->cols;
        out_line[count] = (Vec2){ (float)(node % cols * NODE_M), (float)(node / cols * NODE_M) };
        arrived = ways->from[node] == node;
        node = ways->from[node];
    }
    round_corners(out_line, count);
    return count;
}

static int32_t node_at(const FootwayGround *ground, Vec2 at_m) {
    const int32_t col = (int32_t)clampf(at_m.x / NODE_M + 0.5f, 0, (float)(ground->cols - 1));
    const int32_t row = (int32_t)clampf(at_m.y / NODE_M + 0.5f, 0, (float)(ground->rows - 1));
    return col + row * ground->cols;
}

/* Each point goes to the mean of its neighbours, equally many on either side, so the ends stay
 * where they are. */
static void round_corners(Vec2 *line, int32_t count) {
    Vec2 before[FOOTWAY_MOST_POINTS];
    for (int32_t time = 0; time < ROUND_TIMES; time++) {
        memcpy(before, line, (size_t)count * sizeof *line);
        for (int32_t i = 0; i < count; i++) {
            const int32_t to_end = i < count - 1 - i ? i : count - 1 - i;
            const int32_t reach = to_end < ROUND_REACH ? to_end : ROUND_REACH;
            Vec2 sum = { 0, 0 };
            for (int32_t k = i - reach; k <= i + reach; k++) {
                sum = vec2_add(sum, before[k]);
            }
            line[i] = vec2_scale(sum, 1.0f / (float)(2 * reach + 1));
        }
    }
}
