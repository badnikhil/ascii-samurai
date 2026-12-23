/* the survey of the land on ground whose numbers can be worked out by hand */
#include "check.h"

#include <math.h>

#include "land_survey.h"

#define POSTS_X 160
#define POSTS_Y 96
#define RISE 0.1f /* of the plane, northwards */

typedef struct { /* a plane that comes out of the sea; all water runs along the west edge */
    Terrain terrain;
    uint8_t moisture[POSTS_X * POSTS_Y];
    LandSurvey survey;
} Shore;

static bool shore_setup(Shore *fixture);
static void shore_teardown(Shore *fixture);
FIXTURE(Shore, shore_setup, shore_teardown)

static int32_t cell_at(const LandSurvey *survey, float x, float y);

TEST_F(Shore, moisture_is_the_logarithm_of_area_over_slope) {
    /* ln(100^2 / 0.1), ln(1 / 0.1) */
    CHECK_NEAR(fixture->moisture[50 * POSTS_X] / MOISTURE_STEPS, 11.513, 0.04);
    CHECK_NEAR(fixture->moisture[80 + 50 * POSTS_X] / MOISTURE_STEPS, 2.303, 0.04);
}

TEST_F(Shore, squares_have_the_means_of_their_posts) {
    const LandSurvey *survey = &fixture->survey;
    const int32_t cell = cell_at(survey, 80, 60);
    CHECK_NEAR(survey->height_m[cell], RISE * (land_survey_centre(survey, cell).y - 30), 1e-4);
    CHECK_NEAR(survey->steep[cell], RISE, 1e-5);
    CHECK_NEAR(survey->steep_wide[cell], RISE, 1e-5);
    CHECK_NEAR(survey->sandy[cell], 0, 0);
    CHECK_NEAR(survey->sandy[cell_at(survey, 80, 36)], 1, 1e-6); /* 0.6 m above the sea */
}

TEST_F(Shore, distances_run_from_the_sea_and_from_the_river) {
    const LandSurvey *survey = &fixture->survey;
    CHECK_NEAR(survey->to_sea_m[cell_at(survey, 80, 10)], 0, 0);
    CHECK_NEAR(survey->to_sea_m[cell_at(survey, 80, 70)], 40, 4);
    CHECK_NEAR(survey->to_river_m[cell_at(survey, 120, 70)], 120, 4);
    for (int32_t post = (POSTS_Y - 4) * POSTS_X; post < POSTS_Y * POSTS_X; post++) {
        fixture->terrain.height[post] = -1; /* a sea in the north too */
    }
    land_survey_free(&fixture->survey);
    REQUIRE(land_survey_init(&fixture->survey, &fixture->terrain, fixture->moisture));
    CHECK_NEAR(survey->to_sea_m[cell_at(survey, 80, 70)], 24, 2);
}

TEST_F(Shore, between_squares_a_field_is_blended) {
    const LandSurvey *survey = &fixture->survey;
    CHECK_NEAR(land_survey_at(survey, survey->height_m, (Vec2){ 71.3f, 60.7f }), RISE * 30.7f,
               1e-4);
    /* off the map: the nearest there is */
    CHECK_NEAR(land_survey_at(survey, survey->to_river_m, (Vec2){ -50, 60 }), 0, 0);
}

TEST_F(Shore, blur_keeps_the_sum_of_a_spike_in_the_middle) {
    static float spike[POSTS_X * POSTS_Y / (SURVEY_CELL_M * SURVEY_CELL_M)];
    const LandSurvey *survey = &fixture->survey;
    const int32_t cells = survey->cols * survey->rows, middle = cell_at(survey, 80, 48);
    spike[middle] = 9;
    land_survey_blur(survey, spike, 1, spike);
    float sum = 0;
    for (int32_t i = 0; i < cells; i++) {
        sum += spike[i];
    }
    CHECK_NEAR(sum, 9, 1e-5);
    CHECK_NEAR(spike[middle + 1 + survey->cols], 1, 1e-6);
    CHECK_NEAR(spike[middle + 2], 0, 0);
}

static bool shore_setup(Shore *fixture) {
    Terrain *t = &fixture->terrain;
    if (!terrain_init(t, POSTS_X, POSTS_Y) || !terrain_add_catchments(t)) {
        return false;
    }
    t->sea_level_m = 0;
    for (int32_t i = 0; i < POSTS_X * POSTS_Y; i++) {
        const bool is_river = i % POSTS_X == 0;
        t->height[i] = RISE * (float)(i / POSTS_X - 30);
        t->catchment[i] = (uint16_t)((is_river ? 100 : 1) * CATCHMENT_STEPS_PER_M);
    }
    terrain_update_height_bounds(t);
    moisture_map(t, fixture->moisture);
    return land_survey_init(&fixture->survey, t, fixture->moisture);
}

static void shore_teardown(Shore *fixture) {
    land_survey_free(&fixture->survey);
    terrain_shutdown(&fixture->terrain);
}

static int32_t cell_at(const LandSurvey *survey, float x, float y) {
    return (int32_t)x / SURVEY_CELL_M + (int32_t)y / SURVEY_CELL_M * survey->cols;
}
