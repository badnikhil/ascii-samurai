#include "check.h"

#include <math.h>
#include <stdlib.h>

#include "terrain_erosion.h"

#define COLS 12
#define ROWS 9
#define POSTS (COLS * ROWS)
#define SPACING_M 4.0f
#define HIGH_M 50.0f
#define EPS_M 1e-4
#define FILL_TOLERANCE_M 0.02 /* filled ground rises by at most 1 mm per metre */
#define PLAIN 96
#define AT(col, row) ((col) + (row) * COLS)

typedef struct {
    float height_m[POSTS];
    HeightGrid grid;
    Drainage drainage;
} Land;

static bool land_setup(Land *fixture);
static void land_teardown(Land *fixture);
static void raise_everything(Land *land, float height_m);
static void dig_channel(Land *land, float height_m);
static float steepest(HeightGrid grid);

FIXTURE(Land, land_setup, land_teardown)

/* a hollow behind a rim with gaps 7 m and 7.5 m high fills up to 7 m */
TEST_F(Land, a_pit_fills_to_its_lowest_pass) {
    raise_everything(fixture, 3);
    for (int32_t row = 2; row <= 6; row++) {
        for (int32_t col = 3; col <= 8; col++) {
            bool rim = row == 2 || row == 6 || col == 3 || col == 8;
            fixture->height_m[AT(col, row)] = rim ? 9 : 1;
        }
    }
    fixture->height_m[AT(8, 4)] = 7;
    fixture->height_m[AT(3, 4)] = fixture->height_m[AT(5, 2)] = 7.5f;
    drainage_route(&fixture->drainage, fixture->grid);
    for (int32_t col = 4; col <= 7; col++) {
        CHECK_NEAR(fixture->height_m[AT(col, 4)], 7.0, FILL_TOLERANCE_M);
    }
    CHECK_NEAR(fixture->height_m[AT(3, 4)], 7.5, 0.0);
    CHECK_NEAR(fixture->height_m[AT(1, 1)], 3.0, FILL_TOLERANCE_M);
}

TEST_F(Land, every_inner_post_drains_to_a_lower_neighbour_handled_before_it) {
    for (int32_t i = 0; i < POSTS; i++) {
        fixture->height_m[i] = (float)(i * 37 % 23);
    }
    drainage_route(&fixture->drainage, fixture->grid);
    int32_t place[POSTS], wrong = 0;
    for (int32_t i = 0; i < POSTS; i++) {
        place[fixture->drainage.order[i]] = i;
    }
    for (int32_t i = 0; i < POSTS; i++) {
        int32_t to = fixture->drainage.downstream[i];
        bool border =
            i % COLS == 0 || i % COLS == COLS - 1 || i / COLS == 0 || i / COLS == ROWS - 1;
        bool next_to = abs(i % COLS - to % COLS) <= 1 && abs(i / COLS - to / COLS) <= 1;
        bool lower = fixture->height_m[to] < fixture->height_m[i];
        wrong += border ? to != i : !(next_to && lower && place[to] < place[i]);
    }
    CHECK_INT(wrong, 0);
}

/* Falling 10 degrees off south the way south is the steepest, although the diagonal neighbour is
 * lower; from 22.5 degrees on it is the diagonal. */
TEST_F(Land, water_takes_the_steepest_way_not_the_lowest_neighbour) {
    static const struct {
        float off_south_rad;
        int32_t step;
    } PLANES[] = { { 0.1745f, -COLS }, { 0.6109f, -COLS + 1 }, { -0.6109f, -COLS - 1 } };
    for (int32_t plane = 0; plane < 3; plane++) {
        float east = -sinf(PLANES[plane].off_south_rad), north = cosf(PLANES[plane].off_south_rad);
        for (int32_t i = 0; i < POSTS; i++) {
            fixture->height_m[i] = 50 + east * (float)(i % COLS) + north * (float)(i / COLS);
        }
        drainage_route(&fixture->drainage, fixture->grid);
        int32_t other_ways = 0;
        for (int32_t i = AT(1, 1); i < AT(COLS - 1, ROWS - 2); i++) {
            bool border = i % COLS == 0 || i % COLS == COLS - 1;
            other_ways += !border && fixture->drainage.downstream[i] - i != PLANES[plane].step;
        }
        CHECK_INT(other_ways, 0);
    }
}

/* a filled lake is level but for a millimetre a metre; still no stream runs straight across it */
TEST(water_bends_on_its_way_over_filled_ground) {
    static float height_m[PLAIN * PLAIN];
    for (int32_t i = 0; i < PLAIN * PLAIN; i++) {
        int32_t col = i % PLAIN, row = i / PLAIN;
        bool rim = col == 0 || row == 0 || col == PLAIN - 1 || row == PLAIN - 1;
        height_m[i] = rim ? 9 : 1;
    }
    height_m[PLAIN / 2 * PLAIN] = 2; /* the outlet, in the middle of the west side */
    Drainage drainage;
    REQUIRE(drainage_init(&drainage, PLAIN * PLAIN));
    drainage_route(&drainage, (HeightGrid){ height_m, PLAIN, PLAIN, 1 });
    int32_t longest = 0;
    for (int32_t row = 1; row < PLAIN - 1; row++) {
        int32_t post = PLAIN - 2 + row * PLAIN, run = 0, step = 0;
        while (drainage.downstream[post] != post) {
            int32_t next_step = drainage.downstream[post] - post;
            run = next_step == step ? run + 1 : 1;
            longest = run > longest ? run : longest;
            step = next_step;
            post += step;
        }
        CHECK_INT(post, PLAIN / 2 * PLAIN);
    }
    CHECK(longest < 40);
    drainage_free(&drainage);
}

/* one channel through high ground: post k from its mouth drains itself and all above it */
TEST_F(Land, catchment_grows_down_the_channel) {
    raise_everything(fixture, HIGH_M);
    dig_channel(fixture, 0);
    drainage_route(&fixture->drainage, fixture->grid);
    const float *catchment_m2 = fixture->drainage.catchment_m2;
    for (int32_t col = 1; col < COLS - 2; col++) {
        CHECK(catchment_m2[AT(col, 4)] >= catchment_m2[AT(col + 1, 4)] + SPACING_M * SPACING_M);
    }
    float at_the_border_m2 = 0;
    for (int32_t i = 0; i < POSTS; i++) {
        at_the_border_m2 += fixture->drainage.downstream[i] == i ? catchment_m2[i] : 0;
    }
    CHECK_NEAR(at_the_border_m2, POSTS * SPACING_M * SPACING_M, 0.0);
}

/* sea in reach of the border keeps its bed, holes included; a landlocked hole becomes land */
TEST_F(Land, only_a_landlocked_sea_is_filled) {
    raise_everything(fixture, 2);
    for (int32_t col = 0; col < 5; col++) {
        fixture->height_m[AT(col, 4)] = col == 3 ? -8 : -1;
    }
    fixture->height_m[AT(8, 4)] = -5;
    drainage_route(&fixture->drainage, fixture->grid);
    CHECK_NEAR(fixture->height_m[AT(3, 4)], -8.0, 0.0);
    CHECK_NEAR(fixture->height_m[AT(4, 4)], -1.0, 0.0);
    CHECK_NEAR(fixture->height_m[AT(8, 4)], 2.0, FILL_TOLERANCE_M);
}

/* A river in balance: its bed is cut as fast as the land rises, so each stretch slopes by
 * uplift / (incision * sqrt(catchment)). Three rows, so the banks are border and stand still, and
 * the only water in the channel is its own: post `col` drains the COLS - 1 - col posts from itself
 * to the channel's end. */
TEST_F(Land, a_river_settles_at_the_slope_that_balances_the_uplift) {
    const HeightGrid gorge = { fixture->height_m, COLS, 3, SPACING_M };
    float uplift_m[POSTS];
    raise_everything(fixture, HIGH_M);
    for (int32_t i = 0; i < POSTS; i++) {
        uplift_m[i] = 0.5f;
    }
    for (int32_t col = 0; col < COLS - 1; col++) {
        fixture->height_m[AT(col, 1)] = 0;
    }
    const RiverErosion rivers = { .uplift_m = uplift_m, .incision = 0.2f, .rounds = 400 };
    terrain_erode_rivers(&fixture->drainage, gorge, &rivers);
    for (int32_t col = 1; col < COLS - 1; col++) {
        float rise_m = fixture->height_m[AT(col, 1)] - fixture->height_m[AT(col - 1, 1)];
        float catchment_m2 = (float)(COLS - 1 - col) * SPACING_M * SPACING_M;
        CHECK_REL(rise_m / SPACING_M, 0.5f / (0.2f * sqrtf(catchment_m2)), 0.01);
    }
}

/* a 50 m needle under a limit of 0.5 becomes a cone: 2 m less per post, sqrt(2) times that on
 * the diagonal */
TEST_F(Land, slope_limit_turns_a_needle_into_a_cone) {
    raise_everything(fixture, 0);
    fixture->height_m[AT(5, 4)] = HIGH_M;
    terrain_limit_slope(fixture->grid, 0.5f);
    CHECK_NEAR(fixture->height_m[AT(5, 4)], 2.0, EPS_M);

    raise_everything(fixture, HIGH_M);
    fixture->height_m[AT(5, 4)] = 0;
    terrain_limit_slope(fixture->grid, 0.5f);
    CHECK_NEAR(fixture->height_m[AT(5, 4)], 0.0, 0.0);
    CHECK_NEAR(fixture->height_m[AT(8, 4)], 6.0, EPS_M);
    CHECK_NEAR(fixture->height_m[AT(5, 1)], 6.0, EPS_M);
    CHECK_NEAR(fixture->height_m[AT(2, 7)], 3 * 2 * sqrt(2), EPS_M);
    CHECK_NEAR(fixture->height_m[AT(11, 8)], 2 * 2 + 4 * 2 * sqrt(2), EPS_M);
    CHECK(steepest(fixture->grid) <= 0.5f + 1e-5f);
}

/* prints one line on stderr */
#ifndef __SANITIZE_ADDRESS__ /* there an impossible size ends the process instead */
TEST(drainage_without_memory_fails_and_holds_nothing) {
    Drainage drainage;
    CHECK(!drainage_init(&drainage, -1));
    CHECK(drainage.order == NULL && drainage.heap == NULL);
    drainage_free(&drainage);
}
#endif

static bool land_setup(Land *fixture) {
    fixture->grid = (HeightGrid){ fixture->height_m, COLS, ROWS, SPACING_M };
    return drainage_init(&fixture->drainage, POSTS);
}

static void land_teardown(Land *fixture) {
    drainage_free(&fixture->drainage);
}

static void raise_everything(Land *land, float height_m) {
    for (int32_t i = 0; i < POSTS; i++) {
        land->height_m[i] = height_m;
    }
}

/* along row 4 from the west border to one post short of the east one */
static void dig_channel(Land *land, float height_m) {
    for (int32_t col = 0; col < COLS - 1; col++) {
        land->height_m[AT(col, 4)] = height_m;
    }
}

static float steepest(HeightGrid grid) {
    float steepest = 0;
    for (int32_t row = 0; row < grid.rows - 1; row++) {
        for (int32_t col = 1; col < grid.cols - 1; col++) {
            const float *here = grid.height_m + col + row * grid.cols, *north = here + grid.cols;
            float straight = fmaxf(fabsf(here[1] - here[0]), fabsf(north[0] - here[0]));
            float diagonal = fmaxf(fabsf(north[1] - here[0]), fabsf(north[-1] - here[0]));
            steepest = fmaxf(steepest, fmaxf(straight, diagonal / sqrtf(2)) / grid.spacing_m);
        }
    }
    return steepest;
}
