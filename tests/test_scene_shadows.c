/* scene shadows: its keys bring the light they promise, and there is something to cast a shadow */
#include "check.h"

#include <math.h>

#include "celestial.h"
#include "scene_list.h"

#define SEED 7

typedef struct {
    const SceneDef *def;
    Sim sim;
} ShadowScene;

static bool shadows_setup(ShadowScene *fixture);
static void shadows_teardown(ShadowScene *fixture);
static float altitude_deg(Vec3 direction);
static float grass_cover_at(const Sim *sim, Vec2 at_m);

FIXTURE(ShadowScene, shadows_setup, shadows_teardown)

TEST_F(ShadowScene,
       keys_bring_a_low_sun_in_the_east_a_high_one_a_low_one_in_the_west_and_the_moon) {
    const SkyLight *light = sim_sky(&fixture->sim);
    fixture->def->on_key(&fixture->sim, 0);
    CHECK_NEAR(altitude_deg(light->sun_dir), 10, 5);
    CHECK(light->sun_dir.x > 0.8f);
    fixture->def->on_key(&fixture->sim, 1);
    CHECK_NEAR(altitude_deg(light->sun_dir), 78, 1);
    fixture->def->on_key(&fixture->sim, 2);
    CHECK_NEAR(altitude_deg(light->sun_dir), 10, 5);
    CHECK(light->sun_dir.x < -0.8f);
    fixture->def->on_key(&fixture->sim, 3);
    CHECK(altitude_deg(light->sun_dir) < -18);
    CHECK(light->moon_lux > 0.15f);
}

/* the figures of the almanac can be read off it: ./game --almanac 172 */
TEST_F(ShadowScene, a_post_of_two_metres_stands_near_the_start) {
    const Vec2 start = fixture->def->places[0].at_m;
    ColliderId ids[16];
    const int32_t count = colliders_query_circle(&fixture->sim.colliders, start, 4, ids, 16);
    int32_t posts = 0;
    for (int32_t i = 0; i < count; i++) {
        const Shape *s = &colliders_get(&fixture->sim.colliders, ids[i])->shape;
        posts += s->z1 - terrain_height(&fixture->sim.terrain, s->at.x, s->at.y) == 2.0f &&
                 s->radius_m > 0 && s->radius_m < 0.1f;
    }
    CHECK_INT(posts, 1);
}

TEST_F(ShadowScene, the_start_is_bare_and_level_and_the_second_place_lies_in_the_grass) {
    const Vec2 start = fixture->def->places[0].at_m, meadow = fixture->def->places[1].at_m;
    CHECK_INT((int32_t)grass_cover_at(&fixture->sim, start), 0);
    CHECK(grass_cover_at(&fixture->sim, meadow) > 0);
    CHECK_NEAR(terrain_height(&fixture->sim.terrain, start.x, start.y), 0, 0.1f);
}

static bool shadows_setup(ShadowScene *fixture) {
    fixture->def = scene_find("shadows");
    if (!fixture->def || !sim_init(&fixture->sim, &(SimConfig){ .seed = SEED })) {
        return false;
    }
    sim_hold_weather(&fixture->sim, REGIME_CLEAR);
    fixture->def->setup(&fixture->sim);
    return true;
}

static void shadows_teardown(ShadowScene *fixture) {
    sim_shutdown(&fixture->sim);
}

static float altitude_deg(Vec3 direction) {
    return asinf(direction.z) * 57.29578f;
}

static float grass_cover_at(const Sim *sim, Vec2 at_m) {
    const GroundCell cell = ground_cell_of(at_m);
    return (float)sim->grass.cover[ground_index(&sim->ground, cell.ix, cell.iy)];
}
