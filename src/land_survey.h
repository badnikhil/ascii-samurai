/* land_survey: the ground in large. For each square of 4 m: how high, steep and moist it is and how
 * far off the sea and the next river are; and the same averaged over the squares around. It is what
 * the places (biome_places) and the kinds of country (biomes) are chosen by. Used at start-up only.
 * Of the maths library only sqrtf, so every machine finds the same bits. */
#ifndef LAND_SURVEY_H
#define LAND_SURVEY_H
#include <stdbool.h>
#include <stdint.h>

#include "must_check.h"
#include "terrain.h"
#include "vec.h"

#define SURVEY_CELL_M 4
/* the root of the area behind a stream that always has water: half a hectare. From half of that on
 * it has a bed (ground_material_at), but water only now and then. */
#define RIVER_ROOT_M 70.0f
#define MOISTURE_STEPS 16.0f /* of the moisture index in a byte, per 1 */

typedef struct {
    const Terrain *terrain; /* borrowed */
    int32_t cols, rows;     /* squares */
    /* one value for each square, row-major, the south-west one first */
    float *height_m, *steep; /* means; steep: rise over run */
    float *moist;            /* the mean moisture index */
    float *sandy;            /* the share of it that is low enough to be sand */
    float *to_sea_m, *to_river_m;
    /* the means over the squares within the reach given in land_survey.c */
    float *steep_wide, *moist_wide, *height_wide_m, *sandy_wide;
    float *memory; /* the one block behind all of them */
} LandSurvey;

/* `moisture` as moisture_map leaves it. False (with a message) when the memory is not there. */
MUST_CHECK bool land_survey_init(LandSurvey *survey, const Terrain *t, const uint8_t *moisture);
void land_survey_free(LandSurvey *survey); /* safe on a zeroed one */

/* The topographic wetness index of every post (Beven and Kirkby 1979): the logarithm of the area
 * that drains through it over its slope, both in metres. High where much water arrives and leaves
 * slowly. In steps of 1 / MOISTURE_STEPS. */
void moisture_map(const Terrain *t, uint8_t *out_moisture);

/* means over the squares up to `reach` squares away along each axis; `in` and `out` may be one */
void land_survey_blur(const LandSurvey *survey, const float *in, int32_t reach, float *out);

static inline Vec2 land_survey_centre(const LandSurvey *survey, int32_t cell) {
    const float middle_m = (SURVEY_CELL_M - 1) / 2.0f; /* of the posts of a square */
    return (Vec2){ (float)(cell % survey->cols * SURVEY_CELL_M) + middle_m,
                   (float)(cell / survey->cols * SURVEY_CELL_M) + middle_m };
}

/* one of the fields at any point, blended between the squares */
static inline float land_survey_at(const LandSurvey *survey, const float *field, Vec2 at_m) {
    const float middle_m = (SURVEY_CELL_M - 1) / 2.0f;
    const float x =
        clampf((at_m.x - middle_m) / SURVEY_CELL_M, 0, (float)survey->cols - TERRAIN_EDGE_INSET_M);
    const float y =
        clampf((at_m.y - middle_m) / SURVEY_CELL_M, 0, (float)survey->rows - TERRAIN_EDGE_INSET_M);
    const int32_t col = (int32_t)x, row = (int32_t)y;
    const float *south = field + col + row * survey->cols, *north = south + survey->cols;
    const float along = x - (float)col;
    return lerpf(lerpf(south[0], south[1], along), lerpf(north[0], north[1], along),
                 y - (float)row);
}

/* rise over run at a post, the steepest way, from the posts on either side */
static inline float terrain_post_slope(const Terrain *t, int32_t x, int32_t y) {
    const float *here = t->height + x + y * t->posts_x;
    const bool west = x > 0, east = x < t->posts_x - 1, south = y > 0, north = y < t->posts_y - 1;
    const float rise_x = here[east] - here[-(int32_t)west];
    const float rise_y = here[north ? t->posts_x : 0] - here[south ? -t->posts_x : 0];
    return vec2_len((Vec2){ rise_x / (float)(west + east), rise_y / (float)(south + north) });
}

/* the root of the area that drains through a post, metres; 0 where no water was routed */
static inline float terrain_post_root_m(const Terrain *t, int32_t post) {
    return t->catchment ? (float)t->catchment[post] / CATCHMENT_STEPS_PER_M : 0;
}
#endif
