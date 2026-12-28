#include "snow_moved.h"

#include <math.h>
#include <string.h>

#define CELLS SNOW_SHELTER_CELLS
#define REACH_M 3.0f /* no flame and no heap goes farther */
#define SLUMPS_FROM_M 0.85f /* a heap grows no higher, it only gets broader; estimated */

/* What a flame gives, against what cold air and an open sky take from the snow. Old values from
 * memory: snow keeps nearly nothing of the heat that is thrown at it from itself, 334 kJ/kg melt
 * it, and still air takes some 12 W/m2 for each degree. */
#define TAKES_UP 0.95f
#define SKY_TAKES_W 25.0f
#define AIR_TAKES_W_C 12.0f
#define MM_H_PER_W (3600.0f / 334e3f)
/* estimated: what comes through the straw over a hearth, right over it and a metre aside */
#define HEARTH_W 140.0f
#define HEARTH_WIDE_M 0.9f

typedef struct {
    int32_t x0, y0, x1, y1;
} Cells;

static Cells cells_round(const Snow *snow, Vec2 at_m, float reach_m);
static void show(Snow *snow, int32_t cell);

void snow_moved_forget(Snow *snow) {
    memset(snow->moved, 0, CELLS * CELLS * sizeof *snow->moved);
    for (int32_t i = 0; i < CELLS * CELLS; i++) {
        show(snow, i);
    }
    snow->shelter_changes++;
}

/* for the card */
static void show(Snow *snow, int32_t cell) {
    const SnowMoved *moved = &snow->moved[cell];
    const float ground = clampf(moved->ground / (moved->ground > 0 ? SNOW_PILE_MOST_M : 1), -1, 1);
    snow->shelter[cell].ground =
        (uint8_t)lroundf(SNOW_AS_IT_FELL + ground * (UINT8_MAX - SNOW_AS_IT_FELL));
    snow->shelter[cell].roof = (uint8_t)lroundf((1 - moved->roof_bare) * UINT8_MAX);
}

Vec2 snow_moved_middle(const Snow *snow, int32_t cell) {
    return (Vec2){ snow->shelter_from_m.x + ((float)(cell % CELLS) + 0.5f) * SNOW_SHELTER_CELL_M,
                   snow->shelter_from_m.y + ((float)(cell / CELLS) + 0.5f) * SNOW_SHELTER_CELL_M };
}

int32_t snow_moved_cell(const Snow *snow, Vec2 at_m) {
    const int32_t x = floor_to_i32((at_m.x - snow->shelter_from_m.x) / SNOW_SHELTER_CELL_M);
    const int32_t y = floor_to_i32((at_m.y - snow->shelter_from_m.y) / SNOW_SHELTER_CELL_M);
    const bool is_on = snow->shelter_key != 0 && x >= 0 && y >= 0 && x < CELLS && y < CELLS;
    return is_on ? x + y * CELLS : -1;
}

static Cells cells_round(const Snow *snow, Vec2 at_m, float reach_m) {
    const Vec2 off = vec2_scale(vec2_sub(at_m, snow->shelter_from_m), 1 / SNOW_SHELTER_CELL_M);
    const float reach = reach_m / SNOW_SHELTER_CELL_M;
    const bool is_there = snow->shelter_key != 0;
    return (Cells){ (int32_t)clampf(off.x - reach, 0, CELLS),
                    (int32_t)clampf(off.y - reach, 0, CELLS),
                    is_there ? (int32_t)clampf(off.x + reach + 1, 0, CELLS) : 0,
                    is_there ? (int32_t)clampf(off.y + reach + 1, 0, CELLS) : 0 };
}

void snow_moved_pile(Snow *snow, Vec2 at_m, float m3, float wide_m) {
    const float deepest_m = m3 / (PI_F * wide_m * wide_m); /* of a bell of that breadth */
    const Cells near = cells_round(snow, at_m, fminf(2 * wide_m, REACH_M));
    for (int32_t y = near.y0; y < near.y1; y++) {
        for (int32_t x = near.x0; x < near.x1; x++) {
            const int32_t cell = x + y * CELLS;
            const float far_m = vec2_len(vec2_sub(snow_moved_middle(snow, cell), at_m)) / wide_m;
            float *ground = &snow->moved[cell].ground;
            const float room = fmaxf(1 - fmaxf(*ground, 0) / SLUMPS_FROM_M, 0);
            *ground += room * deepest_m * expf(-far_m * far_m);
            show(snow, cell);
        }
    }
    snow->shelter_changes++;
}

void snow_moved_bare_roof(Snow *snow, Vec2 at_m, float bare) {
    const int32_t cell = snow_moved_cell(snow, at_m);
    if (cell >= 0) {
        snow->moved[cell].roof_bare = bare;
        show(snow, cell);
        snow->shelter_changes++;
    }
}

void snow_moved_step(Snow *snow, float hours) {
    const float fell = snow->rate_mm_h * hours / fmaxf(snow->lying_mm[0], 1);
    if (fell <= 0 || snow->shelter_key == 0) {
        return;
    }
    for (int32_t i = 0; i < CELLS * CELLS; i++) {
        SnowMoved *moved = &snow->moved[i];
        if (moved->ground < 0 || moved->roof_bare > 0) {
            moved->ground = moved->ground < 0 ? fminf(moved->ground + fell, 0) : moved->ground;
            moved->roof_bare = fmaxf(moved->roof_bare - fell, 0);
            show(snow, i);
        }
    }
    snow->shelter_changes++;
}

static float melts_mm(float watts_m2, float air_c, float hours) {
    const float frost_w = SKY_TAKES_W + AIR_TAKES_W_C * fmaxf(-air_c, 0);
    return hours * MM_H_PER_W * fmaxf(watts_m2 - frost_w, 0);
}

void snow_moved_melt(Snow *snow, const SnowWarmth *flame, float air_c, float hours) {
    const Cells near = cells_round(snow, flame->at_m, REACH_M);
    const float lies_mm = fmaxf(snow->lying_mm[0], 1);
    for (int32_t y = near.y0; y < near.y1; y++) {
        for (int32_t x = near.x0; x < near.x1; x++) {
            const int32_t cell = x + y * CELLS;
            const Vec2 off = vec2_sub(snow_moved_middle(snow, cell), flame->at_m);
            const float far_m = sqrtf(vec2_dot(off, off) + flame->up_m * flame->up_m);
            const float comes_w = TAKES_UP * flame->watts / (4 * PI_F * far_m * far_m) *
                                  flame->up_m / far_m; /* how flat it falls on level ground */
            const float gone_mm = melts_mm(comes_w, air_c, hours);
            float *ground = &snow->moved[cell].ground;
            if (gone_mm > 0) { /* first what lies on top, as metres of old snow */
                *ground = *ground > 0 ? fmaxf(*ground - gone_mm / snow->kg_per_m3, 0)
                                      : fmaxf(*ground - gone_mm / lies_mm, -1);
                show(snow, cell);
            }
        }
    }
    snow->shelter_changes++;
}

void snow_moved_melt_roof(Snow *snow, Vec2 hearth_m, float air_c, float hours) {
    const Cells near = cells_round(snow, hearth_m, REACH_M);
    const float lies_mm = fmaxf(snow->lying_mm[0], 1);
    for (int32_t y = near.y0; y < near.y1; y++) {
        for (int32_t x = near.x0; x < near.x1; x++) {
            const int32_t cell = x + y * CELLS;
            const float far =
                vec2_len(vec2_sub(snow_moved_middle(snow, cell), hearth_m)) / HEARTH_WIDE_M;
            const float gone_mm = melts_mm(HEARTH_W * expf(-far * far), air_c, hours);
            float *bare = &snow->moved[cell].roof_bare;
            *bare = fminf(*bare + gone_mm / lies_mm, 1);
            show(snow, cell);
        }
    }
    snow->shelter_changes++;
}
