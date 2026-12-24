#include "check.h"

#include <math.h>
#include <string.h>

#include "hash.h"
#include "least_cost.h"

#define COLS 17 /* unlike the rows, so that a mixed-up index shows */
#define ROWS 11
#define POSTS (COLS * ROWS)
#define POST(col, row) ((col) + (row) * COLS)

typedef struct {
    float height_m[POSTS];
    uint8_t toll[POSTS];
    int32_t from[POSTS];
    uint32_t cost[POSTS];
} Field;

static Field open_field(void);
static void find_ways(Field *field, int32_t root);
static bool way_passes(const Field *field, int32_t to, int32_t post);
static uint32_t cost_of_step(const Field *field, int32_t post, int32_t to);
static void settle_slowly(const Field *field, int32_t root, uint32_t out_cost[POSTS]);

TEST(level_ground_costs_its_length) {
    Field field = open_field();
    find_ways(&field, POST(2, 3));
    CHECK_INT(field.cost[POST(2, 3)], 0);
    CHECK_INT(field.from[POST(2, 3)], POST(2, 3));
    CHECK_INT(field.cost[POST(12, 3)], 10 * 5 * 2);          /* ten steps east, toll 1 + 1 */
    CHECK_INT(field.cost[POST(2, 10)], 7 * 5 * 2);           /* seven north */
    CHECK_INT(field.cost[POST(6, 7)], 4 * 7 * 2);            /* four aslant */
    CHECK_INT(field.cost[POST(12, 0)], (3 * 7 + 7 * 5) * 2); /* three aslant and seven east */
}

TEST(way_goes_through_the_gap_in_a_wall) {
    Field field = open_field();
    for (int32_t row = 0; row < ROWS; row++) {
        field.toll[POST(8, row)] = row == 9 ? 1 : 0;
    }
    find_ways(&field, POST(1, 1));
    CHECK(way_passes(&field, POST(15, 1), POST(8, 9)));
    CHECK_INT(field.from[POST(8, 4)], WAY_NONE);
    CHECK(field.cost[POST(8, 4)] == WAY_NO_COST);
}

TEST(nothing_behind_a_closed_wall_is_reached) {
    Field field = open_field();
    for (int32_t row = 0; row < ROWS; row++) {
        field.toll[POST(8, row)] = 0;
    }
    find_ways(&field, POST(1, 1));
    int32_t reached = 0;
    for (int32_t post = 0; post < POSTS; post++) {
        reached += field.from[post] != WAY_NONE;
    }
    CHECK_INT(reached, 8 * ROWS);
    find_ways(&field, POST(8, 5)); /* and from a closed post only itself */
    CHECK_INT(field.from[POST(8, 5)], POST(8, 5));
    CHECK_INT(field.from[POST(9, 5)], WAY_NONE);
}

/* The posts are 2 m apart; the rise of 1.5 m is 0.75 straight on and 0.53 aslant. */
TEST(a_step_that_is_too_steep_is_not_taken) {
    Field field = open_field();
    for (int32_t post = 0; post < POSTS; post++) {
        field.height_m[post] = post % COLS >= 8 ? 1.5f : 0;
    }
    find_ways(&field, POST(1, 5));
    CHECK(field.from[POST(8, 5)] == POST(7, 4) || field.from[POST(8, 5)] == POST(7, 6));
    for (int32_t post = 0; post < POSTS; post++) {
        field.height_m[post] *= 1.2f; /* 0.64 aslant */
    }
    find_ways(&field, POST(1, 5));
    CHECK_INT(field.from[POST(8, 5)], WAY_NONE);
    find_ways(&field, POST(15, 5)); /* nor down */
    CHECK_INT(field.from[POST(7, 5)], WAY_NONE);
}

/* straight up a slope of easy_climb: every step twice the price of a level one */
TEST(an_easy_climb_costs_twice_the_level_way) {
    Field field = open_field();
    for (int32_t post = 0; post < POSTS; post++) {
        field.height_m[post] = 0.2f * 2 * (float)(post % COLS);
    }
    find_ways(&field, POST(0, 4));
    CHECK_INT(field.cost[POST(1, 4)], 5 * 2 * 2);
    CHECK_INT(field.cost[POST(0, 5)], 5 * 2);
    CHECK_INT(field.cost[POST(1, 5)], 7 * 2 * 3 / 2); /* aslant it is 1 / sqrt(2) as steep */
}

TEST(a_road_is_worth_a_detour) {
    Field field = open_field();
    memset(field.toll, 9, sizeof field.toll);
    for (int32_t col = 0; col < COLS; col++) {
        field.toll[POST(col, 9)] = 1;
    }
    find_ways(&field, POST(1, 6));
    CHECK(way_passes(&field, POST(15, 6), POST(8, 9)));
    CHECK(!way_passes(&field, POST(3, 6), POST(2, 9)));
}

/* on rough ground, against a search that simply goes on until nothing gets cheaper */
TEST(costs_are_the_least_there_are) {
    int32_t wrong = 0, broken = 0, unreached = 0;
    for (uint32_t salt = 0; salt < 20; salt++) {
        Field field = open_field();
        for (int32_t post = 0; post < POSTS; post++) {
            field.height_m[post] = 1.6f * hash_unit(post, 1, salt);
            field.toll[post] = (uint8_t)(hash2_u32(post, 2, salt) % 9); /* 0 now and then */
        }
        const int32_t root = POST(3 + (int32_t)salt % 9, 4);
        field.toll[root] = 1;
        uint32_t least[POSTS];
        find_ways(&field, root);
        settle_slowly(&field, root, least);
        for (int32_t post = 0; post < POSTS; post++) {
            const int32_t from = field.from[post];
            wrong += field.cost[post] != least[post];
            unreached += from == WAY_NONE;
            broken += from != WAY_NONE && from != post &&
                      field.cost[from] + cost_of_step(&field, from, post) != field.cost[post];
        }
    }
    CHECK_INT(wrong, 0);
    CHECK_INT(broken, 0);
    CHECK(unreached > 100); /* the ground was rough enough to say something */
}

/* four equal ways to each far corner: the post before is the cheapest, then the lowest number */
TEST(of_equal_ways_the_first_post_is_taken) {
    Field field = open_field();
    find_ways(&field, POST(5, 5));
    CHECK_INT(field.from[POST(7, 6)], POST(6, 5)); /* not (6, 6), which costs 14 to reach */
    CHECK_INT(field.from[POST(7, 4)], POST(6, 5));
    CHECK_INT(field.from[POST(8, 7)], POST(7, 6)); /* 24 to reach, as (7, 7) is 28 */
    field.toll[POST(6, 5)] = 0;                    /* now (6, 4) and (6, 6) are as good */
    find_ways(&field, POST(5, 5));
    CHECK_INT(field.from[POST(7, 5)], POST(6, 4));
}

static Field open_field(void) {
    Field field = { 0 };
    memset(field.toll, 1, sizeof field.toll);
    return field;
}

static void find_ways(Field *field, int32_t root) {
    const WayGround ground = { .cols = COLS,
                               .rows = ROWS,
                               .spacing_m = 2,
                               .height_m = field->height_m,
                               .toll = field->toll,
                               .max_climb = 0.6f,
                               .easy_climb = 0.2f };
    CHECK(least_cost_ways(&ground, root, field->from, field->cost));
}

static bool way_passes(const Field *field, int32_t to, int32_t post) {
    for (int32_t steps = 0; steps < POSTS && field->from[to] != WAY_NONE; steps++) {
        if (to == post) {
            return true;
        }
        if (field->from[to] == to) {
            return false;
        }
        to = field->from[to];
    }
    return false;
}

/* by the words of the header; WAY_NO_COST: no such step */
static uint32_t cost_of_step(const Field *field, int32_t post, int32_t to) {
    const int32_t cols = to % COLS - post % COLS, rows = to / COLS - post / COLS;
    const bool is_aslant = cols != 0 && rows != 0;
    const float run_m = is_aslant ? 2 * WAY_DIAGONAL_M : 2;
    const float climb = fabsf(field->height_m[to] - field->height_m[post]) / run_m;
    if (cols * cols > 1 || rows * rows > 1 || to == post || !field->toll[to] ||
        !field->toll[post] || climb > 0.6f) {
        return WAY_NO_COST;
    }
    const float easy = climb / 0.2f;
    const float level = (float)((field->toll[to] + field->toll[post]) * (is_aslant ? 7 : 5));
    return (uint32_t)(level * (1 + easy * easy) + 0.5f);
}

static void settle_slowly(const Field *field, int32_t root, uint32_t out_cost[POSTS]) {
    memset(out_cost, 0xff, POSTS * sizeof *out_cost);
    out_cost[root] = 0;
    for (bool changed = true; changed;) {
        changed = false;
        for (int32_t i = 0; i < POSTS * POSTS; i++) {
            const int32_t post = i / POSTS, to = i % POSTS;
            const uint32_t step = cost_of_step(field, post, to);
            if (step != WAY_NO_COST && out_cost[post] != WAY_NO_COST &&
                out_cost[post] + step < out_cost[to]) {
                out_cost[to] = out_cost[post] + step;
                changed = true;
            }
        }
    }
}
