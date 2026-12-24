/* what the table of the biomes promises to whoever plants by it */
#include "check.h"

#include <string.h>

#include "biome.h"

#define HECTARE_M2 10000.0f

static const Biome WET[] = { BIOME_SEA, BIOME_RIVER, BIOME_POND };
static const Biome KEPT_CLEAR[] = { BIOME_PATH, BIOME_VILLAGE };

TEST(every_biome_has_a_name_of_its_own) {
    for (int32_t i = 0; i < BIOME_COUNT; i++) {
        REQUIRE(BIOME_NAMES[i] && strlen(BIOME_NAMES[i]) > 0);
        CHECK(strlen(BIOME_NAMES[i]) <= 12); /* the width of the legend */
        for (int32_t other = 0; other < i; other++) {
            CHECK(strcmp(BIOME_NAMES[i], BIOME_NAMES[other]) != 0);
        }
    }
}

TEST(densities_are_shares_and_counts) {
    for (int32_t i = 0; i < BIOME_COUNT; i++) {
        const BiomeDensity d = BIOME_DENSITY[i];
        CHECK(d.grass_growth >= 0 && d.grass_growth <= 1);
        CHECK(d.grass_taller >= -0.3f && d.grass_taller <= 0.3f);
        CHECK(d.trees_per_m2 >= 0 && d.trees_per_m2 <= 0.2f);
        CHECK(d.bamboo_per_m2 >= 0 && d.bamboo_per_m2 <= 1);
        CHECK(d.rocks_per_m2 >= 0 && d.rocks_per_m2 <= 1);
        CHECK(d.flowers_per_m2 >= 0 && d.flowers_per_m2 <= 5);
    }
}

/* the meadow is the measure: the owner's meadow must not change by the map */
TEST(meadow_grass_is_the_full_growth) {
    CHECK_NEAR(BIOME_DENSITY[BIOME_MEADOW].grass_growth, 1, 0);
    CHECK_NEAR(BIOME_DENSITY[BIOME_MEADOW].grass_taller, 0, 0);
    CHECK_NEAR(BIOME_DENSITY[BIOME_MEADOW].bamboo_per_m2, 0, 0);
    const float trees = BIOME_DENSITY[BIOME_MEADOW].trees_per_m2 * HECTARE_M2;
    CHECK(trees >= 2 && trees <= 20); /* single ones */
}

/* The densest known stands: a tended moso grove has 0.2 to 0.5 culms per square metre, a wild one
 * up to 1; a grown forest 300 to 1000 trunks per hectare. */
TEST(each_wood_is_made_of_its_own_plant) {
    const BiomeDensity forest = BIOME_DENSITY[BIOME_FOREST], grove = BIOME_DENSITY[BIOME_BAMBOO];
    CHECK(forest.trees_per_m2 >= 0.03f && forest.trees_per_m2 <= 0.1f);
    CHECK_NEAR(forest.bamboo_per_m2, 0, 0);
    CHECK(grove.bamboo_per_m2 >= 0.5f && grove.bamboo_per_m2 <= 1);
    CHECK(grove.trees_per_m2 < 0.1f * forest.trees_per_m2);
    for (int32_t i = 0; i < BIOME_COUNT; i++) {
        CHECK(i == BIOME_BAMBOO || BIOME_DENSITY[i].bamboo_per_m2 == 0);
        CHECK(i == BIOME_FOREST || BIOME_DENSITY[i].trees_per_m2 < forest.trees_per_m2 / 5);
    }
}

TEST(little_light_reaches_the_grass_under_trees_and_least_under_bamboo) {
    const float forest = BIOME_DENSITY[BIOME_FOREST].grass_growth;
    const float grove = BIOME_DENSITY[BIOME_BAMBOO].grass_growth;
    CHECK(forest >= 0.4f && forest <= 0.7f);
    CHECK(grove > 0 && grove < forest / 2);
    CHECK(BIOME_DENSITY[BIOME_WETLAND].grass_growth >= 0.8f);
    CHECK(BIOME_DENSITY[BIOME_WETLAND].grass_taller > 0.1f);
}

TEST(beds_paths_sand_and_rock_are_bare) {
    static const Biome BARE[] = { BIOME_SEA,  BIOME_RIVER, BIOME_POND,
                                  BIOME_PATH, BIOME_BEACH, BIOME_ROCK };
    for (int32_t i = 0; i < 6; i++) {
        CHECK_NEAR(BIOME_DENSITY[BARE[i]].grass_growth, 0, 0);
        CHECK_NEAR(BIOME_DENSITY[BARE[i]].flowers_per_m2, 0, 0);
        CHECK_NEAR(BIOME_DENSITY[BARE[i]].trees_per_m2, 0, 0);
    }
    for (int32_t i = 0; i < 3; i++) {
        CHECK_NEAR(BIOME_DENSITY[WET[i]].bamboo_per_m2, 0, 0);
    }
}

TEST(nothing_stands_in_the_way_on_paths_and_little_in_the_village) {
    for (int32_t i = 0; i < 2; i++) {
        const BiomeDensity clear = BIOME_DENSITY[KEPT_CLEAR[i]];
        CHECK_NEAR(clear.rocks_per_m2 + clear.bamboo_per_m2, 0, 0);
    }
    CHECK_NEAR(BIOME_DENSITY[BIOME_PATH].trees_per_m2, 0, 0);
    const BiomeDensity village = BIOME_DENSITY[BIOME_VILLAGE];
    CHECK(village.grass_growth >= 0.4f && village.grass_growth <= 0.8f);
    CHECK(village.grass_taller <= -0.15f); /* kept short */
    CHECK(village.trees_per_m2 * HECTARE_M2 <= 20);
}

TEST(stones_lie_where_rock_breaks_and_where_water_brings_them) {
    const float meadow = BIOME_DENSITY[BIOME_MEADOW].rocks_per_m2;
    CHECK(meadow > 0);
    CHECK(BIOME_DENSITY[BIOME_ROCK].rocks_per_m2 >= 10 * meadow);
    CHECK(BIOME_DENSITY[BIOME_RIVER].rocks_per_m2 >= 10 * meadow);
    CHECK(BIOME_DENSITY[BIOME_FOREST].rocks_per_m2 >= meadow);
}
