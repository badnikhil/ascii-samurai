/* surroundings: the map of what lies around her. */
#include "check.h"

#include "nature_fixture.h"
#include "surroundings.h"

FIXTURE(Outdoors, outdoors_setup, outdoors_teardown)

static bool pond_in_the_east(Vec2 at_m, FootingKind *out_kind) {
    *out_kind = FOOTING_WATER;
    return at_m.x > 68 && at_m.y > 60;
}

static bool map_is_that_of_a_new_one(const Surroundings *around, const Sim *sim, Vec2 at_m) {
    Surroundings fresh = { 0 };
    surroundings_follow(&fresh, sim, pond_in_the_east, at_m);
    for (int32_t y = fresh.south_m; y < fresh.south_m + SURROUNDINGS_SIDE; y++) {
        for (int32_t x = fresh.west_m; x < fresh.west_m + SURROUNDINGS_SIDE; x++) {
            if (surroundings_kind(around, x, y) != surroundings_kind(&fresh, x, y)) {
                return false;
            }
        }
    }
    return true;
}

TEST_F(Outdoors, map_tells_grass_soil_rock_pond_sea_roof_and_tree_apart) {
    Sim *sim = &fixture->sim;
    Terrain *t = &sim->terrain;
    grass_make_bare(&sim->grass, ground_index(sim->grass.grid, 240, 240));
    grass_make_bare(&sim->grass,
                    ground_index(sim->grass.grid, 242, 242)); /* the middle of 60, 60 */
    t->height[58 + 72 * t->posts_x] = 5;                      /* steep */
    for (int32_t i = 0; i < 4; i++) {
        t->height[57 + i % 2 + (57 + i / 2) * t->posts_x] = -2; /* square 57, 57 */
    }
    t->sea_level_m = -1.5f;
    const Shape house = shape_wall((Vec3){ 64, 70, 0 }, (Vec2){ 3, 2 }, 2.7f);
    const Shape trunk = shape_post((Vec3){ 70.5f, 58.5f, 0 }, 0.2f, 3);
    const Shape stool = shape_post((Vec3){ 64.5f, 60.5f, 0 }, 0.4f, 0.5f);
    colliders_add(&sim->colliders, &house, &SURFACE_HARD_SOIL);
    colliders_add(&sim->colliders, &trunk, &SURFACE_HARD_SOIL);
    colliders_add(&sim->colliders, &stool, &SURFACE_WOOD);
    Surroundings around = { 0 };
    surroundings_follow(&around, sim, pond_in_the_east, (Vec2){ 64, 64 });
    CHECK_INT(surroundings_kind(&around, 62, 62), AROUND_GRASS);
    CHECK_INT(surroundings_kind(&around, 60, 60), AROUND_SOIL);
    CHECK_INT(surroundings_kind(&around, 57, 57), AROUND_SEA);
    CHECK_INT(surroundings_kind(&around, 72, 66), AROUND_POND);
    CHECK_INT(surroundings_kind(&around, 63, 69), AROUND_ROOF);
    CHECK_INT(surroundings_kind(&around, 70, 58), AROUND_TREE);
    CHECK_INT(surroundings_kind(&around, 64, 60), AROUND_GRASS); /* a stool is not overhead */
}

TEST_F(Outdoors, map_that_went_with_her_is_that_of_the_place) {
    const Shape trunk = shape_post((Vec3){ 80.5f, 58.5f, 0 }, 0.2f, 3);
    colliders_add(&fixture->sim.colliders, &trunk, &SURFACE_HARD_SOIL);
    Surroundings around = { 0 };
    Vec2 at = { 60, 60 };
    for (int32_t i = 0; i < SECONDS(3); i++) { /* a run to the north-east, then a leap */
        surroundings_follow(&around, &fixture->sim, pond_in_the_east, at);
        at = vec2_add(at, (Vec2){ 0.11f, 0.07f });
    }
    CHECK(map_is_that_of_a_new_one(&around, &fixture->sim, (Vec2){ at.x - 0.11f, at.y - 0.07f }));
    surroundings_follow(&around, &fixture->sim, pond_in_the_east, (Vec2){ 3, 120 });
    CHECK(map_is_that_of_a_new_one(&around, &fixture->sim, (Vec2){ 3, 120 }));
}

TEST_F(Outdoors, new_thing_is_noticed_within_seconds) {
    Surroundings around = { 0 };
    const Vec2 at = { 64, 64 };
    surroundings_follow(&around, &fixture->sim, NULL, at);
    CHECK_INT(surroundings_kind(&around, 66, 66), AROUND_GRASS);
    const Shape trunk = shape_post((Vec3){ 66.5f, 66.5f, 0 }, 0.2f, 3);
    colliders_add(&fixture->sim.colliders, &trunk, &SURFACE_HARD_SOIL);
    for (int32_t i = 0; i < SECONDS(6); i++) {
        surroundings_follow(&around, &fixture->sim, NULL, at);
    }
    CHECK_INT(surroundings_kind(&around, 66, 66), AROUND_TREE);
}
