#include <math.h>
#include <stdio.h>

#include "check.h"

#include "biomes_fixture.h"

static float level_at(int32_t from, int32_t to, float part);

TEST(water_at_rest_stands_at_the_level_of_the_sea_or_the_pond) {
    const Island *island = default_island();
    const Biomes *biomes = &island->biomes;
    const Terrain *t = &island->terrain;
    CHECK_NEAR(biomes_water_level_m(biomes, t, (Vec2){ 3, 3 }), t->sea_level_m, 0);
    CHECK_NEAR(biomes_water_level_m(biomes, t, HOME_M), t->sea_level_m, 0);
    CHECK_INT(biomes_at(biomes, NAN, NAN), BIOME_SEA); /* the first post */
    CHECK_NEAR(biomes_water_level_m(biomes, t, (Vec2){ NAN, NAN }), t->sea_level_m, 0);
    const Vec2 pond_m = biomes->places[PLACE_POND].at_m, ford_m = biomes->places[PLACE_FORD].at_m;
    CHECK_NEAR(biomes_water_level_m(biomes, t, pond_m), biomes->pond_level_m, 0);
    CHECK_INT(biomes_at(biomes, ford_m.x, ford_m.y), BIOME_RIVER);
    const float deep_m =
        biomes_water_level_m(biomes, t, ford_m) - terrain_height(t, ford_m.x, ford_m.y);
    CHECK(deep_m >= 0.2f && deep_m <= 0.6f);
}

/* the sea comes into the mouths of the rivers, and the level goes on from one into the other */
TEST(level_of_the_water_hardly_steps_where_a_river_meets_the_sea) {
    const Biomes *biomes = &default_island()->biomes;
    float highest_step_m = 0;
    int32_t mouths = 0;
    for (int32_t post = ISLAND_POSTS; post < POSTS; post++) {
        for (int32_t i = 0; i < 2; i++) {
            const int32_t beside = i == 0 ? post - 1 : post - ISLAND_POSTS;
            const Biome here = (Biome)biomes->biome[post], there = (Biome)biomes->biome[beside];
            if ((here == BIOME_SEA && there == BIOME_RIVER) ||
                (here == BIOME_RIVER && there == BIOME_SEA)) {
                highest_step_m = fmaxf(
                    highest_step_m, fabsf(level_at(post, post, 0) - level_at(beside, beside, 0)));
                mouths++;
            }
        }
    }
    printf("    mouths: the level steps by up to %.2f m\n", (double)highest_step_m);
    CHECK(mouths > 10);
    CHECK(highest_step_m < 0.4f);
}

/* Between a post of the pond and its dry neighbour the level is the same all the way, so the
 * ground cuts the water and not the edge of a post. */
TEST(level_of_the_pond_reaches_over_its_shore) {
    const Biomes *biomes = &default_island()->biomes;
    int32_t shore = 0, cut_off = 0;
    for (int32_t post = ISLAND_POSTS; post < POSTS; post++) {
        for (int32_t i = 0; i < 2; i++) {
            const int32_t beside = i == 0 ? post - 1 : post - ISLAND_POSTS;
            if ((biomes->biome[post] == BIOME_POND) != (biomes->biome[beside] == BIOME_POND)) {
                shore++;
                cut_off += level_at(post, beside, 0.2f) != biomes->pond_level_m ||
                           level_at(post, beside, 0.8f) != biomes->pond_level_m;
            }
        }
    }
    CHECK(shore > 50);
    CHECK_INT(cut_off, 0);
}

/* of the water on the default island, on the way from post to post */
static float level_at(int32_t from, int32_t to, float part) {
    const Island *island = default_island();
    return biomes_water_level_m(&island->biomes, &island->terrain,
                                vec2_lerp(point_of(from), point_of(to), part));
}
