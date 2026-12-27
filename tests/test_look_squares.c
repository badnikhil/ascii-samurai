#include "check.h"

#include <stdlib.h>

#include "ground_material.h"
#include "look_squares.h"

#define SIDE 64 /* posts of the small land */
#define SEA_M (-100.0f)

typedef struct {
    uint8_t ground[SIDE * SIDE];
    LookWater water[SIDE * SIDE];
    float height[SIDE * SIDE];
    LookLand land;
} Small;

static void dry_earth(Small *small);
static uint8_t square_of(const LookSquares *squares, int32_t x, int32_t y);

TEST(dry_earth_is_plain_and_beyond_it_is_wild) {
    static Small small;
    LookSquares squares;
    dry_earth(&small);
    small.land.cols = SIDE - 8; /* 14 squares of 16 */
    REQUIRE(look_squares_make(&squares, &small.land, SEA_M));
    CHECK_INT(squares.side, SIDE / LOOK_SQUARE_M);
    CHECK_INT(square_of(&squares, 0, 0), LAND_PLAIN);
    CHECK_INT(square_of(&squares, SIDE - 9, 30), LAND_PLAIN);
    CHECK_INT(square_of(&squares, SIDE - 8, 30), LAND_WILD);
    look_squares_free(&squares);
}

/* the water itself is asked for within a post of the pixel, the stones on its bank within three */
TEST(water_marks_all_squares_from_which_it_is_asked_for) {
    static Small small;
    LookSquares squares;
    dry_earth(&small);
    const int32_t x = 33, y = 30;
    small.water[x + y * SIDE].depth = INT16_MAX / 16;
    REQUIRE(look_squares_make(&squares, &small.land, SEA_M));
    for (int32_t post = 0; post < SIDE * SIDE; post++) {
        const int32_t col = post % SIDE, row = post / SIDE;
        const int32_t off = abs(col - x) > abs(row - y) ? abs(col - x) : abs(row - y);
        const uint8_t land = square_of(&squares, col, row);
        CHECK(off > 1 || land == LAND_WILD);
        CHECK(off > 3 || land >= LAND_BANK);
        CHECK(off <= 1 + LOOK_SQUARE_M || land != LAND_WILD);
        CHECK(off <= 3 + LOOK_SQUARE_M || land == LAND_PLAIN);
    }
    look_squares_free(&squares);
}

TEST(each_ground_has_the_program_that_can_draw_it) {
    static const struct {
        uint8_t ground;
        float depth_m, way;
        uint8_t land;
    } CASES[] = {
        { GROUND_EARTH, -8, 0, LAND_PLAIN },   { GROUND_TRODDEN, -8, -1, LAND_PLAIN },
        { GROUND_LITTER, -1, 0, LAND_PLAIN },  { GROUND_PEBBLES, -8, 0, LAND_BANK },
        { GROUND_EARTH, -0.5f, 0, LAND_BANK }, { GROUND_EARTH, -0.05f, 0, LAND_WILD },
        { GROUND_EARTH, -8, 1, LAND_WILD },    { GROUND_ROCK, -8, 0, LAND_WILD },
        { GROUND_SAND, -8, 0, LAND_WILD },     { GROUND_WET_SAND, -8, 0, LAND_WILD },
    };
    for (size_t i = 0; i < sizeof CASES / sizeof CASES[0]; i++) {
        static Small small;
        LookSquares squares;
        dry_earth(&small);
        const int32_t post = 30 + 30 * SIDE;
        small.ground[post] = CASES[i].ground;
        small.water[post].depth = (int16_t)(CASES[i].depth_m / LOOK_DEEP_M * INT16_MAX);
        small.water[post].way = (int16_t)(CASES[i].way * INT16_MAX);
        REQUIRE(look_squares_make(&squares, &small.land, SEA_M));
        CHECK_INT(square_of(&squares, 30, 30), CASES[i].land);
        look_squares_free(&squares);
    }
}

TEST(far_out_in_still_water_nothing_else_is_drawn) {
    static Small small;
    LookSquares squares;
    dry_earth(&small);
    for (int32_t post = 0; post < SIDE * SIDE; post++) { /* a lake from 16 to 47 each way */
        const bool is_wet = post % SIDE / 16 % 3 != 0 && post / SIDE / 16 % 3 != 0;
        small.water[post].depth = is_wet ? INT16_MAX / 4 : -INT16_MAX;
    }
    REQUIRE(look_squares_make(&squares, &small.land, SEA_M));
    CHECK_INT(square_of(&squares, 30, 30), LAND_OPEN);
    CHECK_INT(square_of(&squares, 16, 30), LAND_WILD); /* a post of the bank is asked for */
    CHECK_INT(square_of(&squares, 4, 30), LAND_PLAIN);
    REQUIRE(look_squares_halve(&squares));
    CHECK_INT(squares.land[30 / 4 + 30 / 4 * squares.side], LAND_OPEN);
    CHECK_INT(squares.land[16 / 4 + 30 / 4 * squares.side], LAND_WILD); /* some of each */
    look_squares_free(&squares);
    small.water[30 + 30 * SIDE].flow_x = INT16_MAX / 2;
    REQUIRE(look_squares_make(&squares, &small.land, SEA_M));
    CHECK_INT(square_of(&squares, 30, 30), LAND_WILD);
    look_squares_free(&squares);
}

TEST(a_larger_square_has_all_that_is_in_its_four) {
    static Small small;
    LookSquares fine, coarse;
    dry_earth(&small);
    small.ground[20 + 20 * SIDE] = GROUND_ROCK;
    small.ground[50 + 9 * SIDE] = GROUND_PEBBLES;
    REQUIRE(look_squares_make(&fine, &small.land, SEA_M));
    REQUIRE(look_squares_make(&coarse, &small.land, SEA_M));
    REQUIRE(look_squares_halve(&coarse));
    CHECK_INT(coarse.side, fine.side / 2);
    for (int32_t i = 0; i < coarse.side * coarse.side; i++) {
        uint8_t most = LAND_PLAIN;
        for (int32_t k = 0; k < 4; k++) {
            const int32_t x = i % coarse.side * 2 + k % 2, y = i / coarse.side * 2 + k / 2;
            const uint8_t land = fine.land[x + y * fine.side];
            most = land > most ? land : most;
        }
        CHECK_INT(coarse.land[i], most);
    }
    while (look_squares_halve(&coarse)) {
    }
    CHECK_INT(coarse.side, 1);
    CHECK_INT(coarse.land[0], LAND_WILD);
    look_squares_free(&fine);
    look_squares_free(&coarse);
}

static void dry_earth(Small *small) {
    for (int32_t post = 0; post < SIDE * SIDE; post++) {
        small->ground[post] = GROUND_EARTH;
        small->water[post] = (LookWater){ -INT16_MAX, 0, 0, 0 };
        small->height[post] = 0;
    }
    small->land = (LookLand){ .cols = SIDE,
                              .rows = SIDE,
                              .ground = small->ground,
                              .water = small->water,
                              .height = small->height };
}

static uint8_t square_of(const LookSquares *squares, int32_t x, int32_t y) {
    return squares->land[x / LOOK_SQUARE_M + y / LOOK_SQUARE_M * squares->side];
}
