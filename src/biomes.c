#include "biomes.h"

#include <stdio.h>
#include <stdlib.h>

#include "fnv.h"
#include "land_survey.h"
#include "noise.h"

/* the patterns: sizes in metres, and what is added to the seed of each */
#define WOOD_SIZE_M 75.0f
#define GROVE_SIZE_M 60.0f
#define EDGE_SIZE_M 9.0f /* so that no border is smooth */
#define SHORE_SIZE_M 20.0f
#define BEACH_REACH_M 42.0f /* from the sea; low ground farther in is a marsh, not sand */
#define PATH_RADIUS_M 1.1f
#define POND_FREEBOARD_M 0.05f /* the full pond stays so far below its lowest shore */

enum { SALT_WOOD = 11, SALT_GROVE, SALT_EDGE, SALT_SHORE };

typedef struct {
    const Terrain *terrain;
    const LandSurvey *survey;
    const NamedPlace *places;
    Vec2 home_m;
    uint32_t seed;
} Country;

typedef struct {                              /* what decides what grows at a post */
    float height_m, steep, moist, to_river_m; /* of the land around */
    float to_home_m, to_village_m, to_pond_m, to_grove_m;
    float wood, grove, edge; /* patterns, -0.5 .. 0.5 */
    bool is_low;             /* as low as a beach */
} Habitat;

static void classify(Biomes *biomes, const Country *country);
static Biome biome_of(const Country *country, int32_t x, int32_t y);
static Habitat habitat_at(const Country *country, Vec2 at_m);
static Biome growth_of(const Habitat *h);
static float forest_score(const Habitat *h);
static float bamboo_score(const Habitat *h);
static float wetland_score(const Habitat *h);
static float within(float distance_m, float from_m, float to_m);
static void widen_rivers(Biomes *biomes, const Terrain *t);
static bool add_forest_place(Biomes *biomes, const LandSurvey *survey, const PlaceWays *ways);
static void lay_paths(Biomes *biomes, const PlaceWays *ways, Vec2 home_m);
static void lay_line(Biomes *biomes, const Footways *ways, Vec2 to_m);
static void stamp(Biomes *biomes, Vec2 at_m, float radius_m, Biome biome);
static bool can_become(Biome old, Biome now);
static float lowest_shore_m(const Biomes *biomes, const Terrain *t);
static uint32_t hash_all(const Biomes *biomes);

const uint8_t BIOME_GROUND[BIOME_COUNT] = {
    [BIOME_MEADOW] = GROUND_EARTH,    [BIOME_SEA] = GROUND_SAND,
    [BIOME_BEACH] = GROUND_SAND,      [BIOME_ROCK] = GROUND_EARTH, /* the slope says where it is */
    [BIOME_RIVER] = GROUND_PEBBLES,   [BIOME_POND] = GROUND_MUD,
    [BIOME_WETLAND] = GROUND_MUD,     [BIOME_FOREST] = GROUND_LITTER,
    [BIOME_BAMBOO] = GROUND_SHEATHS,  [BIOME_PATH] = GROUND_TRODDEN,
    [BIOME_VILLAGE] = GROUND_TRODDEN, [BIOME_BROOK] = GROUND_EARTH, /* the water says where */
};

bool biomes_make(Biomes *biomes, const Terrain *t, const PlacesConfig *config) {
    const size_t posts = (size_t)t->posts_x * (size_t)t->posts_y;
    *biomes = (Biomes){ .posts_x = t->posts_x,
                        .posts_y = t->posts_y,
                        .biome = malloc(posts),
                        .moisture = malloc(posts) };
    LandSurvey survey = { 0 };
    PlaceWays ways = { 0 };
    bool is_made = false;
    if (!biomes->biome || !biomes->moisture) {
        fprintf(stderr, "biomes: cannot allocate the map of %zu posts\n", posts);
        goto done;
    }
    moisture_map(t, biomes->moisture);
    if (!land_survey_init(&survey, t, biomes->moisture) ||
        !places_choose(&survey, config, &ways, biomes->places)) {
        goto done;
    }
    const Country country = { t, &survey, biomes->places, config->home_m, config->seed };
    classify(biomes, &country);
    widen_rivers(biomes, t);
    if (!add_forest_place(biomes, &survey, &ways)) {
        goto done;
    }
    lay_paths(biomes, &ways, config->home_m);
    biomes->pond_level_m = lowest_shore_m(biomes, t) - POND_FREEBOARD_M;
    biomes->hash = hash_all(biomes);
    is_made = true;
done:
    place_ways_free(&ways);
    land_survey_free(&survey);
    if (!is_made) {
        biomes_free(biomes);
    }
    return is_made;
}

void biomes_free(Biomes *biomes) {
    free(biomes->biome);
    free(biomes->moisture);
    *biomes = (Biomes){ 0 };
}

uint32_t biomes_hash(const Biomes *biomes) {
    return biomes->hash;
}

float biomes_water_level_m(const Biomes *biomes, const Terrain *t, Vec2 at_m) {
    const Biome biome = biomes_at(biomes, at_m.x, at_m.y);
    return biome == BIOME_POND    ? biomes->pond_level_m
           : biome == BIOME_RIVER ? terrain_height(t, at_m.x, at_m.y)
                                  : t->sea_level_m;
}

static void classify(Biomes *biomes, const Country *country) {
    for (int32_t post = 0; post < biomes->posts_x * biomes->posts_y; post++) {
        biomes->biome[post] =
            (uint8_t)biome_of(country, post % biomes->posts_x, post / biomes->posts_x);
    }
}

/* THE RULE: first the shape of the land, by the limits of ground_material_at; then what grows */
static Biome biome_of(const Country *country, int32_t x, int32_t y) {
    const Terrain *t = country->terrain;
    const int32_t post = x + y * t->posts_x;
    const float above_sea_m = t->height[post] - t->sea_level_m;
    const float root_m = terrain_post_root_m(t, post);
    if (above_sea_m < 0) {
        return BIOME_SEA;
    }
    if (terrain_post_slope(t, x, y) > GROUND_ROCK_SLOPE) {
        return BIOME_ROCK;
    }
    if (root_m >= RIVER_ROOT_M / 2) {
        return root_m >= RIVER_ROOT_M ? BIOME_RIVER : BIOME_BROOK;
    }
    const Vec2 at_m = { (float)x, (float)y };
    const float uneven =
        noise2(at_m.x / SHORE_SIZE_M, at_m.y / SHORE_SIZE_M, country->seed + SALT_SHORE) - 0.5f;
    const float reach_m = BEACH_REACH_M + SHORE_SIZE_M * uneven;
    if (above_sea_m < GROUND_SHORE_M &&
        land_survey_at(country->survey, country->survey->to_sea_m, at_m) < reach_m) {
        return BIOME_BEACH;
    }
    const Habitat habitat = habitat_at(country, at_m);
    return growth_of(&habitat);
}

static Habitat habitat_at(const Country *country, Vec2 at_m) {
    const LandSurvey *land = country->survey;
    const NamedPlace *places = country->places;
    const uint32_t seed = country->seed;
    return (Habitat){
        .height_m = land_survey_at(land, land->height_m, at_m),
        .steep = land_survey_at(land, land->steep_wide, at_m),
        .moist = land_survey_at(land, land->moist_wide, at_m),
        .to_river_m = land_survey_at(land, land->to_river_m, at_m),
        .to_home_m = vec2_len(vec2_sub(at_m, country->home_m)),
        .to_village_m = vec2_len(vec2_sub(at_m, places[PLACE_VILLAGE].at_m)),
        .to_pond_m = vec2_len(vec2_sub(at_m, places[PLACE_POND].at_m)),
        .to_grove_m = vec2_len(vec2_sub(at_m, places[PLACE_BAMBOO].at_m)),
        .wood = fbm2(at_m.x / WOOD_SIZE_M, at_m.y / WOOD_SIZE_M, seed + SALT_WOOD, 3) - 0.5f,
        .grove = fbm2(at_m.x / GROVE_SIZE_M, at_m.y / GROVE_SIZE_M, seed + SALT_GROVE, 2) - 0.5f,
        .edge = noise2(at_m.x / EDGE_SIZE_M, at_m.y / EDGE_SIZE_M, seed + SALT_EDGE) - 0.5f,
        .is_low = terrain_height(country->terrain, at_m.x, at_m.y) - country->terrain->sea_level_m <
                  GROUND_SHORE_M,
    };
}

/* The weights and limits from here on are chosen by eye, on the maps of some twenty seeds. */
static Biome growth_of(const Habitat *h) {
    const float pond_m = h->to_pond_m + 7 * h->edge;
    if (pond_m < POND_RADIUS_M) {
        return BIOME_POND;
    }
    if (pond_m < POND_RADIUS_M + 7 || wetland_score(h) > 0.45f) {
        return BIOME_WETLAND;
    }
    if (h->to_village_m + 14 * h->edge < 36) {
        return BIOME_VILLAGE;
    }
    return bamboo_score(h) > 0 ? BIOME_BAMBOO : forest_score(h) > 0 ? BIOME_FOREST : BIOME_MEADOW;
}

/* on hills and slopes that are not too moist, not on the heights; open country around the start,
 * the village and the pond */
static float forest_score(const Habitat *h) {
    const float open = fmaxf(fmaxf(within(h->to_home_m, 55, 110), within(h->to_village_m, 50, 95)),
                             within(h->to_pond_m, 30, 60));
    return 0.55f * (1 - within(h->height_m, 6, 20)) + 0.45f * (1 - within(h->steep, 0.1f, 0.3f)) -
           0.5f * (1 - within(h->moist, 3.6f, 5.2f)) - 1.2f * (1 - within(h->height_m, 34, 44)) +
           3 * h->wood + 0.35f * h->edge - 1.5f * open - 0.42f;
}

/* the grove of the place, and others where slopes begin that are low and moist */
static float bamboo_score(const Habitat *h) {
    const float open = fmaxf(fmaxf(within(h->to_home_m, 55, 110), within(h->to_village_m, 50, 95)),
                             within(h->to_pond_m, 30, 60));
    const float is_place = 1 - h->to_grove_m / 42 + 1.6f * h->grove + 0.3f * h->edge - 0.25f;
    const float elsewhere = 0.6f * (1 - within(h->moist, 3.3f, 4.6f)) +
                            0.6f * (1 - within(h->height_m, 3, 6)) * within(h->height_m, 15, 24) +
                            0.3f * (1 - within(h->steep, 0.07f, 0.13f)) + 3 * h->grove +
                            0.25f * h->edge - 2 * open - 1.45f;
    return fmaxf(is_place, elsewhere);
}

/* the level banks of rivers, moist hollows and low ground behind the beaches */
static float wetland_score(const Habitat *h) {
    return within(h->to_river_m, 3, 16) * within(h->steep, 0.05f, 0.12f) +
           0.5f * (1 - within(h->moist, 4.6f, 6)) + 1.5f * h->grove + 0.4f * h->edge +
           (h->is_low ? 1.0f : 0.0f) - 2 * within(h->to_village_m, 45, 60) -
           2 * within(h->to_home_m, 20, 35);
}

/* 1 up to from, 0 from to on */
static float within(float distance_m, float from_m, float to_m) {
    return 1 - clampf((distance_m - from_m) / (to_m - from_m), 0, 1);
}

/* the more water, the wider the bed */
static void widen_rivers(Biomes *biomes, const Terrain *t) {
    static const struct {
        float root_m, radius_m;
    } WIDTHS[] = { { 100, 1.5f }, { 173, 2.5f } }; /* from 1 hectare and from 3 on */
    for (int32_t post = 0; post < biomes->posts_x * biomes->posts_y; post++) {
        const float root_m = terrain_post_root_m(t, post);
        const Vec2 at_m = { (float)(post % biomes->posts_x), (float)(post / biomes->posts_x) };
        for (int32_t i = 0; i < 2 && root_m >= WIDTHS[i].root_m; i++) {
            if (t->height[post] >= t->sea_level_m) {
                stamp(biomes, at_m, WIDTHS[i].radius_m, BIOME_RIVER);
            }
        }
    }
}

static bool add_forest_place(Biomes *biomes, const LandSurvey *survey, const PlaceWays *ways) {
    float *wooded = calloc((size_t)(survey->cols * survey->rows), sizeof *wooded);
    if (!wooded) {
        fprintf(stderr, "biomes: cannot allocate the share of forest\n");
        return false;
    }
    for (int32_t post = 0; post < biomes->posts_x * biomes->posts_y; post++) {
        const int32_t col = post % biomes->posts_x / SURVEY_CELL_M;
        const int32_t row = post / biomes->posts_x / SURVEY_CELL_M;
        if (biomes->biome[post] == BIOME_FOREST && col < survey->cols && row < survey->rows) {
            wooded[col + row * survey->cols] += 1.0f / (SURVEY_CELL_M * SURVEY_CELL_M);
        }
    }
    places_add_forest(survey, wooded, ways, biomes->places);
    free(wooded);
    return true;
}

static void lay_paths(Biomes *biomes, const PlaceWays *ways, Vec2 home_m) {
    lay_line(biomes, &ways->village, home_m);
    for (PlaceKind place = 0; place < PLACE_COUNT; place++) {
        lay_line(biomes, place_ways_to(ways, place), biomes->places[place].at_m);
    }
}

static void lay_line(Biomes *biomes, const Footways *ways, Vec2 to_m) {
    Vec2 line[FOOTWAY_MOST_POINTS];
    const int32_t count = footways_line(ways, to_m, line);
    for (int32_t i = 1; i < count; i++) { /* every metre: the points are up to 3 m apart */
        stamp(biomes, line[i], PATH_RADIUS_M, BIOME_PATH);
        stamp(biomes, vec2_lerp(line[i - 1], line[i], 0.5f), PATH_RADIUS_M, BIOME_PATH);
    }
}

/* a disc of posts, but for those that stay what they are */
static void stamp(Biomes *biomes, Vec2 at_m, float radius_m, Biome biome) {
    const int32_t x0 = (int32_t)fmaxf(at_m.x - radius_m + 1, 0);
    const int32_t y0 = (int32_t)fmaxf(at_m.y - radius_m + 1, 0);
    for (int32_t y = y0; y < biomes->posts_y && (float)y <= at_m.y + radius_m; y++) {
        for (int32_t x = x0; x < biomes->posts_x && (float)x <= at_m.x + radius_m; x++) {
            uint8_t *post = &biomes->biome[x + y * biomes->posts_x];
            const Vec2 off_m = { (float)x - at_m.x, (float)y - at_m.y };
            if (vec2_dot(off_m, off_m) <= radius_m * radius_m && can_become((Biome)*post, biome)) {
                *post = (uint8_t)biome;
            }
        }
    }
}

/* A path leads through rivers and over beaches, but leaves no trace there; a river cuts through
 * all but rock and the sea. */
static bool can_become(Biome old, Biome now) {
    const bool stays = old == BIOME_SEA || old == BIOME_ROCK;
    const bool washes_off =
        old == BIOME_BEACH || old == BIOME_RIVER || old == BIOME_POND || old == BIOME_BROOK;
    return !stays && !(now == BIOME_PATH && washes_off);
}

/* the lowest of the posts next to the pond */
static float lowest_shore_m(const Biomes *biomes, const Terrain *t) {
    float lowest_m = INFINITY;
    for (int32_t y = 1; y < biomes->posts_y - 1; y++) {
        for (int32_t x = 1; x < biomes->posts_x - 1; x++) {
            const int32_t post = x + y * biomes->posts_x;
            const uint8_t *at = biomes->biome + post;
            const bool by_pond = at[-1] == BIOME_POND || at[1] == BIOME_POND ||
                                 at[-biomes->posts_x] == BIOME_POND ||
                                 at[biomes->posts_x] == BIOME_POND;
            if (*at != BIOME_POND && by_pond) {
                lowest_m = fminf(lowest_m, t->height[post]);
            }
        }
    }
    return lowest_m;
}

static uint32_t hash_all(const Biomes *biomes) {
    const size_t posts = (size_t)biomes->posts_x * (size_t)biomes->posts_y;
    uint32_t hash = fnv1a_bytes(FNV1A_OFFSET_BASIS, biomes->biome, posts);
    hash = fnv1a_bytes(hash, biomes->moisture, posts);
    for (int32_t i = 0; i < PLACE_COUNT; i++) {
        const float place[] = { biomes->places[i].at_m.x, biomes->places[i].at_m.y,
                                biomes->places[i].radius_m };
        hash = fnv1a_bytes(hash, place, sizeof place);
    }
    return fnv1a_bytes(hash, &biomes->pond_level_m, sizeof biomes->pond_level_m);
}
