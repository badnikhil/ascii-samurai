#include "footways.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ground_material.h"
#include "land_survey.h"
#include "least_cost.h"
#include "noise.h"
#include "water_beds.h"

#define NODE_M 2
#define EASY_CLIMB 0.15f /* costs twice the level way; people go up a hillside aslant for it */
#define LEVEL_TOLL 8.0f  /* on average, and the unit of the tolls below */
#define COST_PER_M (2 * LEVEL_TOLL * WAY_STRAIGHT / NODE_M)
#define DRY_M 0.3f          /* above the sea: the waves do not reach it */
#define CLOSED_SLOPE 0.55f  /* near what her feet still hold on (hero.c): 29 degrees */
#define AWKWARD_SLOPE 0.2f  /* ground that leans so costs twice the level toll, whatever way */
#define SAND_TOLL 1.3f      /* times */
#define RIVER_TOLL 7.0f     /* times, so that a path does not wade along a river */
#define BESIDE_RIVER_M 1.0f /* that toll holds so far from the water too */
#define POND_TOLL 12.0f     /* times */
#define FORD_REACH_M 5.0f
#define WIND_SIZE_M 22.0f /* easier and harder ground by turns, so that paths wind */
#define WIND_LEAST 0.25f  /* times; and up to WIND_LEAST + WIND_SPREAD, 1 on average */
#define WIND_SPREAD 1.5f
#define ROUND_REACH 4 /* points on either side that a corner is rounded over, */
#define ROUND_TIMES 2

static void mark_rivers(FootwayGround *ground, const Terrain *t);
static float toll_at(const Terrain *t, const FootwayPlan *plan, Vec2 at_m, bool in_river);
static bool is_beside_rock(const Terrain *t, int32_t x, int32_t y);
static int32_t node_at(const FootwayGround *ground, Vec2 at_m);
static void round_corners(const FootwayGround *ground, Vec2 *line, int32_t count);
static Vec2 mean_round(const Vec2 *point, int32_t reach);
static bool is_too_steep(const FootwayGround *ground, Vec2 a, Vec2 b);
static float height_at(const FootwayGround *ground, Vec2 at_m);

bool footway_ground_init(FootwayGround *ground, const Terrain *t, const FootwayPlan *plan) {
    const int32_t cols = t->posts_x / NODE_M, rows = t->posts_y / NODE_M, nodes = cols * rows;
    *ground = (FootwayGround){ .cols = cols,
                               .rows = rows,
                               .height_m = malloc((size_t)nodes * sizeof *ground->height_m),
                               .toll = calloc((size_t)nodes, sizeof *ground->toll) };
    if (!ground->height_m || !ground->toll) {
        fprintf(stderr, "footways: cannot allocate the ground of %d nodes\n", nodes);
        footway_ground_free(ground);
        return false;
    }
    mark_rivers(ground, t);
    for (int32_t node = 0; node < nodes; node++) {
        const int32_t x = node % cols * NODE_M, y = node / cols * NODE_M;
        const float toll = toll_at(t, plan, (Vec2){ (float)x, (float)y }, ground->toll[node]);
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

/* A toll of 1 for each node in the bed of a river, as wide as its water will be, or a step beside
 * it, and for each node in a brook: they are where a path would run along the water. */
static void mark_rivers(FootwayGround *ground, const Terrain *t) {
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        const float root_m = terrain_post_root_m(t, post);
        if (root_m < RIVER_ROOT_M / 2) {
            continue;
        }
        const float reach_m =
            root_m >= RIVER_ROOT_M ? river_half_width_m(root_m) + BESIDE_RIVER_M : 0;
        const int32_t x = post % t->posts_x, y = post / t->posts_x, around = (int32_t)reach_m;
        for (int32_t i = 0; i < (2 * around + 1) * (2 * around + 1); i++) {
            const int32_t aside = i % (2 * around + 1) - around;
            const int32_t ahead = i / (2 * around + 1) - around;
            const int32_t col = (x + aside) / NODE_M, row = (y + ahead) / NODE_M;
            const bool is_node = (x + aside) % NODE_M == 0 && (y + ahead) % NODE_M == 0;
            if (is_node && x + aside >= 0 && y + ahead >= 0 && col < ground->cols &&
                row < ground->rows && (float)(aside * aside + ahead * ahead) <= reach_m * reach_m) {
                ground->toll[col + row * ground->cols] = 1;
            }
        }
    }
}

/* at a post; 0: closed */
static float toll_at(const Terrain *t, const FootwayPlan *plan, Vec2 at_m, bool in_river) {
    const int32_t x = (int32_t)at_m.x, y = (int32_t)at_m.y, post = x + y * t->posts_x;
    const float above_sea_m = t->height[post] - t->sea_level_m, slope = terrain_post_slope(t, x, y);
    if (above_sea_m < DRY_M || slope > CLOSED_SLOPE || is_beside_rock(t, x, y)) {
        return 0;
    }
    const float awkward = slope / AWKWARD_SLOPE;
    const float wind = noise2(at_m.x / WIND_SIZE_M, at_m.y / WIND_SIZE_M, plan->seed);
    float toll = LEVEL_TOLL * (1 + awkward * awkward) * (WIND_LEAST + WIND_SPREAD * wind);
    toll *= above_sea_m < GROUND_SHORE_M ? SAND_TOLL : 1;
    if (in_river && vec2_len(vec2_sub(at_m, plan->ford_m)) > FORD_REACH_M) {
        toll *= RIVER_TOLL;
    }
    const bool in_pond = vec2_len(vec2_sub(at_m, plan->pond_m)) < plan->pond_radius_m;
    return in_pond ? toll * POND_TOLL : toll;
}

/* there is a post between this node and the next ones that no path can be on */
static bool is_beside_rock(const Terrain *t, int32_t x, int32_t y) {
    for (int32_t i = 0; i < 9; i++) {
        const int32_t aside = x + i % 3 - 1, ahead = y + i / 3 - 1;
        if (aside >= 0 && ahead >= 0 && terrain_post_slope(t, aside, ahead) > GROUND_ROCK_SLOPE) {
            return true;
        }
    }
    return false;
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
    round_corners(ways->ground, out_line, count);
    return count;
}

static int32_t node_at(const FootwayGround *ground, Vec2 at_m) {
    const int32_t col = (int32_t)clampf(at_m.x / NODE_M + 0.5f, 0, (float)(ground->cols - 1));
    const int32_t row = (int32_t)clampf(at_m.y / NODE_M + 0.5f, 0, (float)(ground->rows - 1));
    return col + row * ground->cols;
}

/* Each point goes to the mean of its neighbours, equally many on either side, so the ends stay
 * where they are. Of fewer neighbours where the path would get too steep: it turns back and forth
 * up a hillside, and cut short it would lead straight up. */
static void round_corners(const FootwayGround *ground, Vec2 *line, int32_t count) {
    Vec2 before[FOOTWAY_MOST_POINTS];
    for (int32_t time = 0; time < ROUND_TIMES; time++) {
        memcpy(before, line, (size_t)count * sizeof *line);
        for (int32_t i = 1; i < count - 1; i++) {
            const int32_t to_end = i < count - 1 - i ? i : count - 1 - i;
            int32_t reach = to_end < ROUND_REACH ? to_end : ROUND_REACH;
            line[i] = mean_round(before + i, reach);
            while (reach > 0 && (is_too_steep(ground, line[i - 1], line[i]) ||
                                 is_too_steep(ground, line[i], before[i + 1]))) {
                line[i] = mean_round(before + i, --reach);
            }
        }
    }
}

/* of a point of a line and as many as `reach` on either side */
static Vec2 mean_round(const Vec2 *point, int32_t reach) {
    Vec2 sum = { 0, 0 };
    for (int32_t k = -reach; k <= reach; k++) {
        sum = vec2_add(sum, point[k]);
    }
    return vec2_scale(sum, 1.0f / (float)(2 * reach + 1));
}

static bool is_too_steep(const FootwayGround *ground, Vec2 a, Vec2 b) {
    const float climb_m = height_at(ground, b) - height_at(ground, a);
    return ground->toll[node_at(ground, a)] == 0 ||
           fabsf(climb_m) > FOOTWAY_MAX_CLIMB * vec2_len(vec2_sub(b, a));
}

/* blended between the nodes */
static float height_at(const FootwayGround *ground, Vec2 at_m) {
    const float x = clampf(at_m.x / NODE_M, 0, (float)ground->cols - 1.001f);
    const float y = clampf(at_m.y / NODE_M, 0, (float)ground->rows - 1.001f);
    const int32_t col = (int32_t)x, row = (int32_t)y;
    const float *south = ground->height_m + col + row * ground->cols;
    const float *north = south + ground->cols;
    return lerpf(lerpf(south[0], south[1], x - (float)col),
                 lerpf(north[0], north[1], x - (float)col), y - (float)row);
}
