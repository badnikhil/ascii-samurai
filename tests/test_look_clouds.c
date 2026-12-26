/* the shadows of clouds: how much land they cover, how large they are, where they go */
#include "check.h"

#include <math.h>
#include <stdlib.h>

#include "look_clouds.h"

#define TEXEL_M (CLOUD_ROUND_M / CLOUD_TEXELS)
#define ALOFT 2.0 /* the log law from 10 m to 1000 m over grass of 0.1 m: ln 10000 / ln 100 */

typedef struct {
    uint8_t *map;
} Sky;

static bool sky_setup(Sky *fixture) {
    fixture->map = look_clouds_map();
    return fixture->map != NULL;
}

static void sky_teardown(Sky *fixture) {
    free(fixture->map);
}

static bool is_shaded(const Sky *sky, int32_t x, int32_t y, float share) {
    return (float)sky->map[y * CLOUD_TEXELS + x] < 255 * share;
}

FIXTURE(Sky, sky_setup, sky_teardown)

TEST_F(Sky, clouds_shade_the_share_that_the_weather_has) {
    for (float share = 0.1f; share < 1; share += 0.2f) {
        int32_t shaded = 0;
        for (int32_t i = 0; i < CLOUD_TEXELS * CLOUD_TEXELS; i++) {
            shaded += is_shaded(fixture, i % CLOUD_TEXELS, i / CLOUD_TEXELS, share);
        }
        CHECK_NEAR((double)shaded / (CLOUD_TEXELS * CLOUD_TEXELS), share, 0.01);
    }
}

/* the mean way across a shadow, along a line over the land: 30 to 80 m are asked for */
TEST_F(Sky, shadows_of_a_fair_day_are_as_large_as_a_field) {
    int32_t shaded = 0, edges = 0;
    for (int32_t i = 0; i < CLOUD_TEXELS * CLOUD_TEXELS; i++) {
        const int32_t x = i % CLOUD_TEXELS, y = i / CLOUD_TEXELS;
        const bool here = is_shaded(fixture, x, y, 0.4f);
        shaded += here;
        edges += here && !is_shaded(fixture, (x + 1) % CLOUD_TEXELS, y, 0.4f);
    }
    const float across_m = (float)shaded / (float)edges * TEXEL_M;
    CHECK(across_m > 30);
    CHECK(across_m < 80);
}

/* no step between two neighbours, also over the edge where the map comes again */
TEST_F(Sky, map_joins_its_own_edges) {
    int32_t inside = 0, over_edge = 0;
    for (int32_t y = 0; y < CLOUD_TEXELS; y++) {
        const uint8_t *row = fixture->map + y * CLOUD_TEXELS;
        inside += abs(row[60] - row[61]);
        over_edge += abs(row[CLOUD_TEXELS - 1] - row[0]);
    }
    CHECK(over_edge < 2 * inside);
}

TEST(clouds_go_with_the_wind_at_their_height) {
    static WindField wind;
    wind_init(&wind, 7, (Vec2){ 100, 50 }, (Vec2){ 3, 1 });
    const LookClouds before = look_clouds_at(&wind, 0.4f, 7, 0);
    wind.drift_x_m += 10;
    wind.drift_y_m -= 4;
    const LookClouds after = look_clouds_at(&wind, 0.4f, 7, 0);
    /* a shadow moves with the air when the map's corner goes back against it */
    CHECK_NEAR(remainderf(before.corner_m.x - after.corner_m.x, CLOUD_ROUND_M), 10 * ALOFT, 1e-3);
    CHECK_NEAR(remainderf(before.corner_m.y - after.corner_m.y, CLOUD_ROUND_M), -4 * ALOFT, 1e-3);
    CHECK(after.corner_m.x >= 0 && after.corner_m.x < CLOUD_ROUND_M);
    CHECK_NEAR(after.share, 0.4, 1e-6);
}

TEST(another_seed_has_other_clouds) {
    static WindField wind;
    wind_init(&wind, 7, (Vec2){ 100, 50 }, (Vec2){ 3, 1 });
    const LookClouds one = look_clouds_at(&wind, 0.4f, 7, 0);
    const LookClouds same = look_clouds_at(&wind, 0.4f, 7, 0);
    const LookClouds other = look_clouds_at(&wind, 0.4f, 8, 0);
    CHECK_NEAR(one.corner_m.x, same.corner_m.x, 0);
    CHECK(fabsf(one.corner_m.x - other.corner_m.x) > 1);
}

/* the shadow on a place comes from the cloud that stands before the light there */
TEST(shadow_lies_where_the_light_throws_it) {
    const LookClouds sky = { .corner_m = { 500, 20 }, .share = 0.4f };
    const LookClouds land = look_clouds_thrown(sky, (Vec3){ 0.6f, 0, 0.8f });
    CHECK_NEAR(land.corner_m.x, 500 + 0.75 * (double)CLOUD_BASE_M - 512, 1e-3); /* 3 to 4 */
    CHECK_NEAR(land.corner_m.y, 20, 1e-3);
}
