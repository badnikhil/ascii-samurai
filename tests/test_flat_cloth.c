/* Cloth laid out flat: what was flat keeps its measures, what is held stays, a dome is shared out.
 */
#include "check.h"

#include "flat_cloth.h"

#define COLS 12
#define ROWS 15
#define CELL_M 0.02f

static float side_m(const Vec2 *flat, int32_t a, int32_t b) {
    return vec2_len(vec2_sub(flat[b], flat[a]));
}

static void even(float *larger, float share) {
    for (int32_t row = 0; row < ROWS; row++) {
        larger[row] = share;
    }
}

/* half a pipe is flat cloth rolled up */
TEST(rolled_cloth_gets_its_length_back) {
    Vec3 points[COLS * ROWS];
    Vec2 flat[COLS * ROWS];
    float larger[ROWS];
    const float radius_m = 0.08f, step_rad = 2 * asinf(CELL_M / 2 / radius_m);
    for (int32_t i = 0; i < COLS * ROWS; i++) {
        const float turn = step_rad * (float)(i % COLS), down_m = CELL_M * (float)(i / COLS);
        points[i] = (Vec3){ radius_m * cosf(turn), radius_m * sinf(turn), -down_m };
        flat[i] = (Vec2){ 0.8f * CELL_M * (float)(i % COLS), 1.15f * down_m };
    }
    even(larger, 1);
    flat_cloth_lay(&(FlatNet){ COLS, ROWS, 1, points, larger }, flat);
    CHECK_NEAR(flat[0].x, 0, 1e-6);
    CHECK_NEAR(side_m(flat, 0, COLS - 1), (COLS - 1) * CELL_M, 0.02);
    CHECK_NEAR(side_m(flat, 0, (ROWS - 1) * COLS), (ROWS - 1) * CELL_M, 0.02);
    for (int32_t i = COLS; i < COLS * (ROWS - 2); i++) {
        CHECK_NEAR(side_m(flat, i, i + COLS), CELL_M, 0.2f * CELL_M);
    }
}

TEST(what_is_held_stays_and_larger_cloth_is_larger) {
    Vec3 points[COLS * ROWS];
    Vec2 flat[COLS * ROWS], first[COLS * ROWS];
    float larger[ROWS];
    for (int32_t i = 0; i < COLS * ROWS; i++) {
        points[i] = (Vec3){ 0, CELL_M * (float)(i % COLS), -CELL_M * (float)(i / COLS) };
        first[i] = flat[i] = (Vec2){ CELL_M * (float)(i % COLS), CELL_M * (float)(i / COLS) };
    }
    even(larger, 1.5f);
    flat_cloth_lay(&(FlatNet){ COLS, ROWS, 3, points, larger }, flat);
    for (int32_t i = 0; i < 3; i++) {
        CHECK_NEAR(flat[i].x, first[i].x, 1e-6);
        CHECK_NEAR(flat[i].y, first[i].y, 1e-6);
    }
    const int32_t low = (ROWS - 2) * COLS + COLS / 2;
    CHECK_NEAR(side_m(flat, low, low + 1), 1.5f * CELL_M, 0.2f * CELL_M);
}
