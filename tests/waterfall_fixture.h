/* waterfall_fixture: what the tests of waterfall share: test_waterfall.c, test_waterfall_water.c,
 * test_waterfall_wading.c. */
#ifndef WATERFALL_FIXTURE_H
#define WATERFALL_FIXTURE_H
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "scene.h"

#define SEED 7u
#define POSTS (ISLAND_POSTS * ISLAND_POSTS)
#define HOME_M ((Vec2){ ISLAND_HOME_X_M, ISLAND_HOME_Y_M })
#define VILLAGE_GATE_M ((Vec2){ 554.5f, 409.6f })

typedef struct {
    Terrain terrain;
    Biomes biomes;
    Waterfall fall;
    FallRock rock;
    FallFlow flow;
    float *before_m; /* the land as biomes_make left it */
} Valley;

static inline bool valley_make(Valley *made, uint32_t seed);
static inline const Valley *valley(void);
static inline Scene *at_the_fall(void);

static inline bool valley_make(Valley *made, uint32_t seed) {
    memset(made, 0, sizeof *made);
    made->before_m = malloc(POSTS * sizeof *made->before_m);
    if (!made->before_m || !terrain_generate(&made->terrain, seed) ||
        !biomes_make(&made->biomes, &made->terrain, &(PlacesConfig){ seed, HOME_M })) {
        return false;
    }
    memcpy(made->before_m, made->terrain.height, POSTS * sizeof *made->before_m);
    waterfall_make(&made->fall, &made->terrain, &made->biomes);
    fall_rock_make(&made->rock, &made->fall, &made->terrain);
    fall_flow_make(&made->flow, &made->fall, &made->rock);
    return true;
}

/* made once for all tests of this file */
static inline const Valley *valley(void) {
    static Valley made;
    if (!made.before_m && !valley_make(&made, SEED)) {
        abort();
    }
    return &made;
}

/* the caller shuts it down */
static inline Scene *at_the_fall(void) {
    static Scene scene;
    const SceneConfig config = { .def = scene_find("waterfall"),
                                 .sim = { .seed = SEED },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    return scene_init(&scene, &config) ? &scene : NULL;
}
#endif
