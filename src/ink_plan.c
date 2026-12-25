#include "ink_plan.h"

#include <math.h>
#include <stdlib.h>

#define NOTHING INT16_MIN

static bool covers(const Ink *ink, int32_t ix, int32_t iy);
static void cells_of(const Ink *ink, int32_t out_low[2], int32_t out_high[2]);

bool ink_plan_init(InkPlan *plan) {
    plan->nearest = malloc(INK_PLAN_CELLS * sizeof *plan->nearest);
    for (int32_t i = 0; plan->nearest && i < INK_PLAN_CELLS * INK_PLAN_CELLS; i++) {
        plan->nearest[i / INK_PLAN_CELLS][i % INK_PLAN_CELLS] = NOTHING;
    }
    return plan->nearest != NULL;
}

void ink_plan_shutdown(InkPlan *plan) {
    free(plan->nearest);
    plan->nearest = NULL;
}

bool ink_plan_is_free(const InkPlan *plan, const Ink *ink, float near_m) {
    const int32_t near_mm = (int32_t)(1000 * near_m);
    int32_t low[2], high[2];
    cells_of(ink, low, high);
    for (int32_t iy = low[1]; iy <= high[1]; iy++) {
        for (int32_t ix = low[0]; ix <= high[0]; ix++) {
            if (plan->nearest[iy][ix] > near_mm && covers(ink, ix, iy)) {
                return false;
            }
        }
    }
    return true;
}

void ink_plan_take(InkPlan *plan, const Ink *ink, float near_m, int16_t mark) {
    const int32_t near_mm = (int32_t)(1000 * near_m);
    int32_t low[2], high[2];
    cells_of(ink, low, high);
    for (int32_t iy = low[1]; iy <= high[1]; iy++) {
        for (int32_t ix = low[0]; ix <= high[0]; ix++) {
            if (plan->nearest[iy][ix] < near_mm && covers(ink, ix, iy)) {
                plan->nearest[iy][ix] = mark;
            }
        }
    }
}

static bool covers(const Ink *ink, int32_t ix, int32_t iy) {
    const float half = 0.5f * INK_PLAN_CELLS;
    const Vec2 off = { ((float)ix + 0.5f - half) * INK_PLAN_CELL_M - ink->at.x,
                       ((float)iy + 0.5f - half) * INK_PLAN_CELL_M - ink->at.y };
    const float square = vec2_dot(ink->half_way, ink->half_way);
    const float along = square > 0 ? clampf(vec2_dot(off, ink->half_way) / square, -1, 1) : 0;
    return vec2_len(vec2_sub(off, vec2_scale(ink->half_way, along))) <= ink->thick;
}

/* the first and the last cell that it can touch, both on the plan */
static void cells_of(const Ink *ink, int32_t out_low[2], int32_t out_high[2]) {
    const float middle[2] = { ink->at.x, ink->at.y };
    const float half[2] = { fabsf(ink->half_way.x) + ink->thick,
                            fabsf(ink->half_way.y) + ink->thick };
    for (int32_t i = 0; i < 2; i++) {
        const float last = INK_PLAN_CELLS - 1, from = 0.5f * INK_PLAN_CELLS;
        out_low[i] = (int32_t)clampf((middle[i] - half[i]) / INK_PLAN_CELL_M + from, 0, last);
        out_high[i] = (int32_t)clampf((middle[i] + half[i]) / INK_PLAN_CELL_M + from, 0, last);
    }
}
