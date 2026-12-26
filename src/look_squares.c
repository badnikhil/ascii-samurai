#include "look_squares.h"

#include <stdlib.h>
#include <string.h>

#include "ground_material.h"

/* What wild_land.glsl asks about a pixel it asks within so many posts of it: the borders of the
 * kinds are frayed by 2.2 m, a stone of a river stands on 1.5 m. */
#define ASKS_POSTS 3
#define DRY_M (-0.11f)  /* water so far under the ground is never seen, however ragged the bank */
#define BANK_M (-0.90f) /* from there up to the water the stones of a bank lie */
#define FROM_SEA_M 1.5f /* lower land than this has the sea's sand */

static uint8_t land_of_post(const LookLand *land, int32_t post, float sea_level_m);
static void mark(LookSquares *out, const LookLand *land, int32_t post, uint8_t kind);

bool look_squares_make(LookSquares *out, const LookLand *land, float sea_level_m) {
    const int32_t longest = land->cols > land->rows ? land->cols : land->rows;
    out->side = 1;
    while (out->side * LOOK_SQUARE_M < longest) {
        out->side *= 2;
    }
    const size_t squares = (size_t)out->side * (size_t)out->side;
    out->land = land->ground && land->water ? malloc(squares) : NULL;
    if (!out->land) {
        *out = (LookSquares){ 0 };
        return false;
    }
    memset(out->land, LAND_WILD, squares);
    for (int32_t y = 0; y < land->rows / LOOK_SQUARE_M; y++) {
        memset(out->land + (ptrdiff_t)y * out->side, LAND_PLAIN,
               (size_t)(land->cols / LOOK_SQUARE_M));
    }
    for (int32_t post = 0; post < land->cols * land->rows; post++) {
        const uint8_t kind = land_of_post(land, post, sea_level_m);
        if (kind != LAND_PLAIN) {
            mark(out, land, post, kind);
        }
    }
    return true;
}

static uint8_t land_of_post(const LookLand *land, int32_t post, float sea_level_m) {
    const LookWater water = land->water[post];
    const int32_t kind = land->ground[post];
    const float depth_m = (float)water.depth * (LOOK_DEEP_M / INT16_MAX);
    if (kind == GROUND_SAND || kind == GROUND_WET_SAND || kind == GROUND_ROCK || water.way > 0 ||
        depth_m > DRY_M || land->height[post] < sea_level_m + FROM_SEA_M) {
        return LAND_WILD;
    }
    return kind == GROUND_PEBBLES || depth_m > BANK_M ? LAND_BANK : LAND_PLAIN;
}

static void mark(LookSquares *out, const LookLand *land, int32_t post, uint8_t kind) {
    const int32_t x = post % land->cols, y = post / land->cols;
    for (int32_t row = y - ASKS_POSTS; row <= y + ASKS_POSTS; row += ASKS_POSTS) {
        for (int32_t col = x - ASKS_POSTS; col <= x + ASKS_POSTS; col += ASKS_POSTS) {
            if (col >= 0 && row >= 0 && col < land->cols && row < land->rows) {
                uint8_t *square = out->land + col / LOOK_SQUARE_M + row / LOOK_SQUARE_M * out->side;
                *square = *square > kind ? *square : kind;
            }
        }
    }
}

bool look_squares_halve(LookSquares *squares) {
    const int32_t was = squares->side, side = was / 2;
    if (was <= 1) {
        return false;
    }
    for (int32_t i = 0; i < side * side; i++) { /* in place: what is read lies ahead */
        const uint8_t *from = squares->land + i % side * 2 + (ptrdiff_t)(i / side * 2) * was;
        const uint8_t low = from[0] > from[1] ? from[0] : from[1];
        const uint8_t high = from[was] > from[was + 1] ? from[was] : from[was + 1];
        squares->land[i] = low > high ? low : high;
    }
    squares->side = side;
    return true;
}

void look_squares_free(LookSquares *squares) {
    free(squares->land);
    *squares = (LookSquares){ 0 };
}
