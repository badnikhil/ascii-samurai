/* biome_places: where the named places of an island are: found on the land as it is, for the seed,
 * all of them within reach of the village on foot. */
#ifndef BIOME_PLACES_H
#define BIOME_PLACES_H
#include "footways.h"
#include "land_survey.h"
#include "water_beds.h"

/* Saves know the places by their number: a new one goes to the end. */
typedef enum {
    PLACE_VILLAGE, /* a basin that is level, dry and near a river; all paths start in it. The river
                      may cut off an edge of it: build on the bank of the middle only */
    PLACE_POND,    /* a level hollow beside a river: the middle of its bed */
    PLACE_FORD,    /* where the path meets the river, for a bridge */
    PLACE_BEACH,   /* a broad one in the south */
    PLACE_BAMBOO,  /* the middle of a grove at the foot of the hills */
    PLACE_SHRINE,  /* the top of a hill above the village */
    PLACE_FOREST,  /* the inside of a wood */
    PLACE_PASS,    /* where a path gets over the ridge */
    PLACE_NORTH,   /* the shore beyond the ridge, by the path over the pass */
    PLACE_COUNT
} PlaceKind;

typedef struct {
    Vec2 at_m;
    float radius_m; /* what belongs to it */
} NamedPlace;

typedef struct {
    uint32_t seed;
    Vec2 home_m; /* where the game starts: the village lies near it */
} PlacesConfig;

typedef struct { /* never copy one: the ways point to the ground */
    FootwayGround ground;
    Footways village, pass; /* the ways that start there */
} PlaceWays;

extern const char *const PLACE_NAMES[PLACE_COUNT]; /* for the map */

/* Finds the places, all but the forest, which depends on what grows where, and the ways to them,
 * which the caller frees. A place that the land has no room for is put where the village is, and
 * the village then at home_m. False (with a message) when the memory is not there; then nothing
 * is held. */
MUST_CHECK bool places_choose(const LandSurvey *survey, const PlacesConfig *config,
                              PlaceWays *out_ways, NamedPlace out_places[PLACE_COUNT]);
void place_ways_free(PlaceWays *ways); /* safe on a zeroed one */
/* wooded: the share of the land round each square of the survey that is forest */
void places_add_forest(const LandSurvey *survey, const float *wooded, const PlaceWays *ways,
                       NamedPlace places[PLACE_COUNT]);

/* the ways that the path to a place belongs to */
static inline const Footways *place_ways_to(const PlaceWays *ways, PlaceKind place) {
    return place == PLACE_NORTH ? &ways->pass : &ways->village;
}
#endif
