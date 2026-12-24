#include "land_survey.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ground_material.h"

#define FIELDS 10
#define MOST_SQUARES 1024 /* along an axis */
#define FAR_M 1e6f        /* further than anything is */
#define LEVEL_SLOPE \
    0.01f /* the least slope of the moisture index: level ground is not endlessly wet */
#define LN_2 0.69314718f
/* reaches of the means, in squares */
#define STEEP_REACH 6
#define MOIST_REACH 3
#define HEIGHT_REACH 10
#define SANDY_REACH 4

typedef struct { /* of the posts in a square, summed */
    float height_m, steep, moist, sandy;
    int32_t sea;
    bool river;
} SquareSum;

static float ln_of(float v);
static SquareSum sum_square(const Terrain *t, const uint8_t *moisture, int32_t west, int32_t south);
static void spread_distances(const LandSurvey *survey, float *distance_m);
static float nearer(const LandSurvey *survey, const float *distance_m, int32_t cell, int32_t back);
static void blur_line(float *values, int32_t count, int32_t stride, int32_t reach);

void moisture_map(const Terrain *t, uint8_t *out_moisture) {
    for (int32_t post = 0; post < t->posts_x * t->posts_y; post++) {
        const float root_m = fmaxf(terrain_post_root_m(t, post), 1); /* its own square at least */
        const float slope = terrain_post_slope(t, post % t->posts_x, post / t->posts_x);
        const float index = ln_of(root_m * root_m / fmaxf(slope, LEVEL_SLOPE));
        out_moisture[post] = (uint8_t)clampf(index * MOISTURE_STEPS + 0.5f, 0, UINT8_MAX);
    }
}

/* The natural logarithm of a number above 0, within 1e-5. The library's logf is not the same on
 * every machine. ln m = 2 (x + x^3 / 3 + x^5 / 5 ..), x = (m - 1) / (m + 1), for m in 1 .. 2. */
static float ln_of(float v) {
    const uint32_t mantissa_bits = 23, bias = 127;
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    const float twos = (float)((int32_t)(bits >> mantissa_bits) - (int32_t)bias);
    bits = (bits & ((1u << mantissa_bits) - 1)) | bias << mantissa_bits;
    float m;
    memcpy(&m, &bits, sizeof m);
    const float x = (m - 1) / (m + 1), xx = x * x;
    return twos * LN_2 + 2 * x * (1 + xx * (1 / 3.0f + xx * (1 / 5.0f + xx * (1 / 7.0f + xx / 9))));
}

bool land_survey_init(LandSurvey *survey, const Terrain *t, const uint8_t *moisture) {
    *survey = (LandSurvey){ .terrain = t,
                            .cols = t->posts_x / SURVEY_CELL_M,
                            .rows = t->posts_y / SURVEY_CELL_M };
    assert(survey->cols <= MOST_SQUARES && survey->rows <= MOST_SQUARES);
    const int32_t cells = survey->cols * survey->rows;
    survey->memory = malloc((size_t)cells * FIELDS * sizeof *survey->memory);
    if (!survey->memory) {
        fprintf(stderr, "land survey: cannot allocate %d squares\n", cells);
        return false;
    }
    float **const fields[FIELDS] = { &survey->height_m,      &survey->steep,
                                     &survey->moist,         &survey->sandy,
                                     &survey->to_sea_m,      &survey->to_river_m,
                                     &survey->steep_wide,    &survey->moist_wide,
                                     &survey->height_wide_m, &survey->sandy_wide };
    for (int32_t i = 0; i < FIELDS; i++) {
        *fields[i] = survey->memory + (ptrdiff_t)i * cells;
    }
    const float posts = SURVEY_CELL_M * SURVEY_CELL_M;
    for (int32_t cell = 0; cell < cells; cell++) {
        const SquareSum sum = sum_square(t, moisture, cell % survey->cols * SURVEY_CELL_M,
                                         cell / survey->cols * SURVEY_CELL_M);
        survey->height_m[cell] = sum.height_m / posts;
        survey->steep[cell] = sum.steep / posts;
        survey->moist[cell] = sum.moist / posts;
        survey->sandy[cell] = sum.sandy / posts;
        survey->to_sea_m[cell] = (float)sum.sea > posts / 2 ? 0 : FAR_M;
        survey->to_river_m[cell] = sum.river ? 0 : FAR_M;
    }
    spread_distances(survey, survey->to_sea_m);
    spread_distances(survey, survey->to_river_m);
    land_survey_blur(survey, survey->steep, STEEP_REACH, survey->steep_wide);
    land_survey_blur(survey, survey->moist, MOIST_REACH, survey->moist_wide);
    land_survey_blur(survey, survey->height_m, HEIGHT_REACH, survey->height_wide_m);
    land_survey_blur(survey, survey->sandy, SANDY_REACH, survey->sandy_wide);
    return true;
}

void land_survey_free(LandSurvey *survey) {
    free(survey->memory);
    *survey = (LandSurvey){ 0 };
}

static SquareSum sum_square(const Terrain *t, const uint8_t *moisture, int32_t west,
                            int32_t south) {
    SquareSum sum = { 0 };
    for (int32_t i = 0; i < SURVEY_CELL_M * SURVEY_CELL_M; i++) {
        const int32_t x = west + i % SURVEY_CELL_M, y = south + i / SURVEY_CELL_M;
        const int32_t post = x + y * t->posts_x;
        const float above_sea_m = t->height[post] - t->sea_level_m;
        sum.height_m += t->height[post];
        sum.steep += terrain_post_slope(t, x, y);
        sum.moist += (float)moisture[post] / MOISTURE_STEPS;
        sum.sea += above_sea_m < 0;
        sum.sandy += above_sea_m >= 0 && above_sea_m < GROUND_SHORE_M ? 1.0f : 0.0f;
        sum.river |= above_sea_m >= 0 && terrain_post_root_m(t, post) >= RIVER_ROOT_M;
    }
    return sum;
}

/* From 0 in some squares and FAR_M in all others to the distance from the nearest of the former,
 * at most 8 % too long: two sweeps, each from the neighbours that it has been to already. */
static void spread_distances(const LandSurvey *survey, float *distance_m) {
    const int32_t cells = survey->cols * survey->rows;
    for (int32_t cell = 0; cell < cells; cell++) {
        distance_m[cell] = nearer(survey, distance_m, cell, -1);
    }
    for (int32_t cell = cells - 1; cell >= 0; cell--) {
        distance_m[cell] = nearer(survey, distance_m, cell, 1);
    }
}

/* back: -1 looks west and south, 1 east and north */
static float nearer(const LandSurvey *survey, const float *distance_m, int32_t cell, int32_t back) {
    static const int32_t STEP_COL[] = { 1, 0, 1, -1 }, STEP_ROW[] = { 0, 1, 1, 1 };
    static const float STEP_M[] = { SURVEY_CELL_M, SURVEY_CELL_M, SURVEY_CELL_M * 1.41421356f,
                                    SURVEY_CELL_M * 1.41421356f };
    float least_m = distance_m[cell];
    for (int32_t i = 0; i < 4; i++) {
        const int32_t col = cell % survey->cols + back * STEP_COL[i];
        const int32_t row = cell / survey->cols + back * STEP_ROW[i];
        if (col >= 0 && row >= 0 && col < survey->cols && row < survey->rows) {
            least_m = fminf(least_m, distance_m[col + row * survey->cols] + STEP_M[i]);
        }
    }
    return least_m;
}

void land_survey_blur(const LandSurvey *survey, const float *in, int32_t reach, float *out) {
    memmove(out, in, (size_t)(survey->cols * survey->rows) * sizeof *out);
    for (int32_t row = 0; row < survey->rows; row++) {
        blur_line(out + row * survey->cols, survey->cols, 1, reach);
    }
    for (int32_t col = 0; col < survey->cols; col++) {
        blur_line(out + col, survey->rows, survey->cols, reach);
    }
}

/* fewer values count at the ends of the line */
static void blur_line(float *values, int32_t count, int32_t stride, int32_t reach) {
    float before[MOST_SQUARES];
    for (int32_t i = 0; i < count; i++) {
        before[i] = values[i * stride];
    }
    for (int32_t i = 0; i < count; i++) {
        const int32_t first = i > reach ? i - reach : 0;
        const int32_t last = i + reach < count ? i + reach : count - 1;
        float sum = 0;
        for (int32_t k = first; k <= last; k++) {
            sum += before[k];
        }
        values[i * stride] = sum / (float)(last - first + 1);
    }
}
