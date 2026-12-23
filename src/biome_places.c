#include "biome_places.h"

#define UNSUITED (-INFINITY)
#define VILLAGE_RADIUS_M 38.0f
#define FORD_RADIUS_M 4.0f
#define BEACH_RADIUS_M 12.0f
#define GROVE_RADIUS_M 30.0f
#define TOP_RADIUS_M 8.0f /* of the hill, and of the pass */
#define WOOD_RADIUS_M 20.0f
#define POND_SHORE_M 6.0f /* paths keep so far from it */
#define WOOD_SHARE 0.97f
#define SHRINE_TO_PASS_M 100.0f /* at least: two places, not two names for one hilltop */
/* the ridge runs from west to east; where a path may cross it, from home */
#define RIDGE_FROM_M 120.0f /* north */
#define RIDGE_TO_M 550.0f
#define RIDGE_ASIDE_M 300.0f /* west or east */
#define BESIDE_CREST 2       /* squares: next to the highest one of a column will do too */

typedef struct {
    const LandSurvey *survey;
    Vec2 home_m;
    const NamedPlace *places; /* those that are chosen already */
    const PlaceWays *ways;    /* those that are found already */
    const float *wooded;      /* only for the forest */
} Siting;

/* How well a square of the survey suits a place, the higher the better; UNSUITED: not at all. The
 * weights are chosen by eye, on the maps of some twenty seeds. */
typedef float (*ScoreFn)(const Siting *siting, int32_t cell);

static NamedPlace best_site(const Siting *siting, ScoreFn score, float radius_m);
static Vec2 into_river(const Terrain *t, Vec2 square_m);
static float village_score(const Siting *siting, int32_t cell);
static float pond_score(const Siting *siting, int32_t cell);
static float ford_score(const Siting *siting, int32_t cell);
static float beach_score(const Siting *siting, int32_t cell);
static float grove_score(const Siting *siting, int32_t cell);
static float shrine_score(const Siting *siting, int32_t cell);
static float pass_score(const Siting *siting, int32_t cell);
static float north_score(const Siting *siting, int32_t cell);
static float forest_score(const Siting *siting, int32_t cell);
static bool is_shore(const LandSurvey *survey, int32_t cell);
static bool is_near_crest(const Siting *siting, int32_t cell);
static float from_home_m(const Siting *siting, int32_t cell);
static float from_place_m(const Siting *siting, int32_t cell, PlaceKind place);
static float way_m(const Siting *siting, int32_t cell);

const char *const PLACE_NAMES[PLACE_COUNT] = {
    [PLACE_VILLAGE] = "village", [PLACE_POND] = "pond",     [PLACE_FORD] = "ford",
    [PLACE_BEACH] = "beach",     [PLACE_BAMBOO] = "bamboo", [PLACE_SHRINE] = "shrine hill",
    [PLACE_FOREST] = "forest",   [PLACE_PASS] = "pass",     [PLACE_NORTH] = "north shore",
};

/* one after the other: each looks at those before it */
bool places_choose(const LandSurvey *survey, const PlacesConfig *config, PlaceWays *out_ways,
                   NamedPlace out_places[PLACE_COUNT]) {
    const Siting siting = { survey, config->home_m, out_places, out_ways, NULL };
    *out_ways = (PlaceWays){ 0 };
    for (int32_t i = 0; i < PLACE_COUNT; i++) {
        out_places[i] = (NamedPlace){ config->home_m, 0 };
    }
    out_places[PLACE_VILLAGE] = best_site(&siting, village_score, VILLAGE_RADIUS_M);
    out_places[PLACE_POND] = best_site(&siting, pond_score, POND_RADIUS_M);
    out_places[PLACE_FORD] = best_site(&siting, ford_score, FORD_RADIUS_M);
    out_places[PLACE_FORD].at_m = into_river(survey->terrain, out_places[PLACE_FORD].at_m);
    const FootwayPlan plan = { .seed = config->seed,
                               .pond_m = out_places[PLACE_POND].at_m,
                               .pond_radius_m = POND_RADIUS_M + POND_SHORE_M,
                               .ford_m = out_places[PLACE_FORD].at_m };
    if (!footway_ground_init(&out_ways->ground, survey->terrain, &plan) ||
        !footways_find(&out_ways->village, &out_ways->ground, out_places[PLACE_VILLAGE].at_m)) {
        place_ways_free(out_ways);
        return false;
    }
    out_places[PLACE_BEACH] = best_site(&siting, beach_score, BEACH_RADIUS_M);
    out_places[PLACE_BAMBOO] = best_site(&siting, grove_score, GROVE_RADIUS_M);
    out_places[PLACE_PASS] = best_site(&siting, pass_score, TOP_RADIUS_M);
    out_places[PLACE_SHRINE] = best_site(&siting, shrine_score, TOP_RADIUS_M);
    if (!footways_find(&out_ways->pass, &out_ways->ground, out_places[PLACE_PASS].at_m)) {
        place_ways_free(out_ways);
        return false;
    }
    out_places[PLACE_NORTH] = best_site(&siting, north_score, BEACH_RADIUS_M);
    return true;
}

void places_add_forest(const LandSurvey *survey, const float *wooded, const PlaceWays *ways,
                       NamedPlace places[PLACE_COUNT]) {
    const Siting siting = { survey, places[PLACE_VILLAGE].at_m, places, ways, wooded };
    places[PLACE_FOREST] = best_site(&siting, forest_score, WOOD_RADIUS_M);
}

void place_ways_free(PlaceWays *ways) {
    footways_free(&ways->pass);
    footways_free(&ways->village);
    footway_ground_free(&ways->ground);
}

/* the best square; of equal ones the first */
static NamedPlace best_site(const Siting *siting, ScoreFn score, float radius_m) {
    const LandSurvey *survey = siting->survey;
    NamedPlace best = { siting->places[PLACE_VILLAGE].at_m, radius_m };
    float best_score = UNSUITED;
    for (int32_t cell = 0; cell < survey->cols * survey->rows; cell++) {
        const float here = score(siting, cell);
        if (here > best_score) {
            best_score = here;
            best.at_m = land_survey_centre(survey, cell);
        }
    }
    return best;
}

/* the post with the most water in the square of the survey round a point */
static Vec2 into_river(const Terrain *t, Vec2 square_m) {
    const int32_t west = (int32_t)square_m.x / SURVEY_CELL_M * SURVEY_CELL_M;
    const int32_t south = (int32_t)square_m.y / SURVEY_CELL_M * SURVEY_CELL_M;
    int32_t wettest = west + south * t->posts_x;
    for (int32_t i = 0; i < SURVEY_CELL_M * SURVEY_CELL_M; i++) {
        const int32_t x = west + i % SURVEY_CELL_M, y = south + i / SURVEY_CELL_M;
        const int32_t post = x + y * t->posts_x;
        wettest = terrain_post_root_m(t, post) > terrain_post_root_m(t, wettest) ? post : wettest;
    }
    return (Vec2){ (float)(wettest % t->posts_x), (float)(wettest / t->posts_x) };
}

static float village_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const float home_m = from_home_m(siting, cell), river_m = land->to_river_m[cell];
    if (land->to_sea_m[cell] < 70 || land->height_m[cell] < 2 || river_m < 28 || home_m < 75 ||
        home_m > 170) {
        return UNSUITED;
    }
    return -30 * land->steep_wide[cell] - fabsf(home_m - 100) / 60 - fmaxf(river_m - 60, 0) / 60 -
           fmaxf(land->height_m[cell] - 10, 0) / 5;
}

/* level and moist, and a river near to fill it */
static float pond_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const float village_m = from_place_m(siting, cell, PLACE_VILLAGE);
    if (village_m < 62 || village_m > 150 || from_home_m(siting, cell) < 45 ||
        land->to_sea_m[cell] < 45 || land->height_m[cell] < 1.8f || land->to_river_m[cell] < 24) {
        return UNSUITED;
    }
    return -20 * (land->steep_wide[cell] + land->steep[cell]) + 0.8f * land->moist_wide[cell] -
           fabsf(village_m - 85) / 60;
}

static float ford_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const float village_m = from_place_m(siting, cell, PLACE_VILLAGE);
    if (land->to_river_m[cell] > 0 || land->to_sea_m[cell] < 30 || land->height_m[cell] < 1.3f ||
        village_m < 45) {
        return UNSUITED;
    }
    return -village_m / 60 - 15 * land->steep_wide[cell];
}

static float beach_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    if (!is_shore(land, cell) || land_survey_centre(land, cell).y > siting->home_m.y + 20) {
        return UNSUITED;
    }
    return 2 * land->sandy_wide[cell] - way_m(siting, cell) / 300;
}

/* where the hills begin and it is moist */
static float grove_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const float village_m = from_place_m(siting, cell, PLACE_VILLAGE);
    if (land->to_sea_m[cell] < 70 || land->height_m[cell] < 4 || land->height_m[cell] > 18 ||
        village_m < 95 || village_m > 280 || from_home_m(siting, cell) < 90 ||
        from_place_m(siting, cell, PLACE_POND) < 60) {
        return UNSUITED;
    }
    return 1.2f * land->moist_wide[cell] - 8 * fabsf(land->steep_wide[cell] - 0.16f) -
           way_m(siting, cell) / 300;
}

/* a top that stands out over the land around */
static float shrine_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const float village_m = from_place_m(siting, cell, PLACE_VILLAGE);
    if (land->height_m[cell] < 9 || land->height_m[cell] > 34 || land->steep[cell] > 0.3f ||
        village_m < 100 || village_m > 330 || from_place_m(siting, cell, PLACE_BAMBOO) < 70 ||
        from_place_m(siting, cell, PLACE_PASS) < SHRINE_TO_PASS_M) {
        return UNSUITED;
    }
    return 0.5f * (land->height_m[cell] - land->height_wide_m[cell]) - 4 * land->steep[cell] -
           way_m(siting, cell) / 200;
}

/* low, and not far */
static float pass_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const Vec2 from_home = vec2_sub(land_survey_centre(land, cell), siting->home_m);
    if (from_home.y < RIDGE_FROM_M || from_home.y > RIDGE_TO_M ||
        fabsf(from_home.x) > RIDGE_ASIDE_M || !is_near_crest(siting, cell)) {
        return UNSUITED;
    }
    return -6 * land->height_m[cell] - 0.6f * way_m(siting, cell) - 0.2f * fabsf(from_home.x);
}

/* the farther north the better, as long as it is not much farther to go */
static float north_score(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const float y = land_survey_centre(land, cell).y;
    const float north_m = y - siting->places[PLACE_PASS].at_m.y;
    if (!is_shore(land, cell) || north_m < 60 || y < siting->home_m.y + 270) {
        return UNSUITED;
    }
    const float cost_m = footways_cost_m(&siting->ways->pass, land_survey_centre(land, cell));
    return 2 * land->sandy_wide[cell] + fminf(north_m, 350) / 120 - cost_m / 300;
}

static float forest_score(const Siting *siting, int32_t cell) {
    if (siting->wooded[cell] < WOOD_SHARE ||
        from_place_m(siting, cell, PLACE_SHRINE) < WOOD_RADIUS_M + TOP_RADIUS_M ||
        from_place_m(siting, cell, PLACE_PASS) < WOOD_RADIUS_M + TOP_RADIUS_M) {
        return UNSUITED;
    }
    return -way_m(siting, cell);
}

/* on dry sand, a few steps from the water, not where a river runs out */
static bool is_shore(const LandSurvey *survey, int32_t cell) {
    return survey->to_sea_m[cell] > 7 && survey->to_sea_m[cell] < 16 &&
           survey->to_river_m[cell] > 15 && survey->sandy[cell] == 1;
}

/* the highest land from south to north */
static bool is_near_crest(const Siting *siting, int32_t cell) {
    const LandSurvey *land = siting->survey;
    const int32_t col = cell % land->cols, row = cell / land->cols;
    const int32_t first = (int32_t)((siting->home_m.y + RIDGE_FROM_M) / SURVEY_CELL_M);
    const int32_t end = (int32_t)((siting->home_m.y + RIDGE_TO_M) / SURVEY_CELL_M);
    int32_t top = first;
    for (int32_t at = first; at < end && at < land->rows; at++) {
        const float here_m = land->height_m[col + at * land->cols];
        top = here_m > land->height_m[col + top * land->cols] ? at : top;
    }
    return row >= top - BESIDE_CREST && row <= top + BESIDE_CREST;
}

static float from_home_m(const Siting *siting, int32_t cell) {
    return vec2_len(vec2_sub(land_survey_centre(siting->survey, cell), siting->home_m));
}

static float from_place_m(const Siting *siting, int32_t cell, PlaceKind place) {
    const Vec2 at_m = siting->places[place].at_m;
    return vec2_len(vec2_sub(land_survey_centre(siting->survey, cell), at_m));
}

/* from the village, in metres of level meadow; infinite where no path can lead, and a score with
 * that in it is UNSUITED */
static float way_m(const Siting *siting, int32_t cell) {
    return footways_cost_m(&siting->ways->village, land_survey_centre(siting->survey, cell));
}
