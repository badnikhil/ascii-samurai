/* the outline of the land behind the slab, on grounds simple enough to work it out by hand */
#include "check.h"

#include <math.h>

#include "far_land.h"
#include "sky_view.h"
#include "terrain_island.h"

#define COLS 320
#define ROWS 90
#define HORIZON_ROW 64
#define NORTH (SKY_AIR_COLS / 2) /* the columns of the net that look there */
#define WEST 0
#define POSTS 256
#define EYE_M 1.6f
#define HERS_M 60 /* how far north she stands on the test grounds */

static Terrain ground_in_bands(float sea_level_m, const float (*bands)[2], int32_t count);
static SkyAir outline_from(const Terrain *t, float x, float y);
static float row_of_rise(float rise);

/* 20 m high from post 204 on; the coarse posts at 200 and 208 have it half and whole, and the best
 * step stands at 146 m, 206 m north: about 17.5 m of it */
TEST(plateau_to_the_north_rises_over_the_horizon) {
    Terrain t = ground_in_bands(TERRAIN_NO_SEA, (const float[][2]){ { 204, 20 } }, 1);
    const SkyAir air = outline_from(&t, 128, HERS_M);
    const float top = air.far_land[NORTH].r * (ROWS - 1);
    CHECK_NEAR(top, row_of_rise((20 - EYE_M) / 148), 0.5f);
    CHECK(top < HORIZON_ROW - 4);
    CHECK(air.far_land[NORTH].g > 1); /* land all the way down */
    terrain_shutdown(&t);
}

/* no sea: level land goes on to the horizon, 1.6 m under her eyes at 1000 m */
TEST(level_land_ends_at_the_horizon) {
    Terrain t = ground_in_bands(TERRAIN_NO_SEA, NULL, 0);
    const SkyAir air = outline_from(&t, 128, HERS_M);
    CHECK_NEAR(air.far_land[NORTH].r * (ROWS - 1), HORIZON_ROW, 0.15f);
    CHECK_NEAR(air.far_land[WEST].r * (ROWS - 1), HORIZON_ROW, 0.3f);
    terrain_shutdown(&t);
}

/* 1 m high up to post 147, then 5 m deep: the brink of the land, 1.6 m under her eyes and 76 to 78
 * m off, hides its own shore */
TEST(sea_shows_beyond_the_shore) {
    Terrain t = ground_in_bands(0, (const float[][2]){ { 0, 1 }, { 148, -5 } }, 2);
    const SkyAir air = outline_from(&t, 128, HERS_M);
    CHECK_NEAR(air.far_land[NORTH].r * (ROWS - 1), row_of_rise(-EYE_M / 77), 0.1f);
    CHECK(air.far_land[NORTH].g > 1);
    terrain_shutdown(&t);
}

/* water from 80 to 160, a coast 10 m high after it: water shows below its shore */
TEST(land_across_the_water_stands_on_its_shore) {
    Terrain t = ground_in_bands(0, (const float[][2]){ { 0, 1 }, { 80, -5 }, { 160, 10 } }, 3);
    const SkyAir air = outline_from(&t, 128, HERS_M);
    const float top = air.far_land[NORTH].r * (ROWS - 1);
    const float foot = air.far_land[NORTH].g * (ROWS - 1);
    CHECK_NEAR(top, row_of_rise((10 - 1 - EYE_M) / 106), 0.4f);
    CHECK_NEAR(foot, row_of_rise(-(1 + EYE_M) / 98), 0.15f);
    terrain_shutdown(&t);
}

/* From a hill 20 m high a flat beach that ends at 147.5 is the farthest land. Its end, worked back
 * from the outline, stays there: steps of 8 m do not show, only that the ground bends within one.
 */
TEST(shore_stays_where_it_is_while_she_walks) {
    Terrain t =
        ground_in_bands(0, (const float[][2]){ { 0, 20 }, { 60, 0.05f }, { 148, -0.05f } }, 3);
    for (float y = 36; y <= 44; y += 0.5f) {
        const float row = outline_from(&t, 128, y).far_land[NORTH].r * (ROWS - 1);
        const float fall = tanf(2 * atanf((row - HORIZON_ROW) / 80));
        CHECK_NEAR(y + (20 + EYE_M) / fall, 147.5f, 1);
    }
    terrain_shutdown(&t);
}

TEST(open_sea_has_no_land) {
    Terrain t = ground_in_bands(0, (const float[][2]){ { 0, 1 }, { 80, -5 } }, 2);
    const SkyAir air = outline_from(&t, 128, HERS_M);
    CHECK_NEAR(air.far_land[NORTH].r, air.far_land[NORTH].g, 0.0);
    terrain_shutdown(&t);
}

/* a hill to the north-east stands right of the middle, at 45 degrees: tan 22.5 of the half width */
TEST(hill_in_the_north_east_stands_there) {
    Terrain t = ground_in_bands(TERRAIN_NO_SEA, NULL, 0);
    terrain_add_hill(&t, (Vec2){ 28 + 120, HERS_M + 120 }, 30, 10);
    const SkyAir air = outline_from(&t, 28, HERS_M);
    int32_t highest = 0;
    for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
        highest = air.far_land[col].r < air.far_land[highest].r ? col : highest;
    }
    CHECK_NEAR(highest, NORTH + 0.4142f * NORTH, 1);
    terrain_shutdown(&t);
}

/* Running over the highest hill of the island, 7.5 cm a step, a column moves by half a pixel on
 * average. A headland that comes into its line of sight makes it jump, as in the world, but that is
 * one in some thousand. */
TEST(outline_glides_as_she_runs) {
    static Terrain island;
    REQUIRE(terrain_generate(&island, 7));
    SkyAir before = outline_from(&island, 483, 600);
    float sum = 0;
    int32_t seen = 0, jumps = 0;
    for (int32_t step = 1; step <= 240; step++) {
        const SkyAir now = outline_from(&island, 483, 600 + 0.075f * (float)step);
        for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
            if (before.far_land[col].r < 1 && now.far_land[col].r < 1) {
                const float rows = (ROWS - 1) * fabsf(now.far_land[col].r - before.far_land[col].r);
                sum += rows;
                jumps += rows > 0.35f;
                seen++;
            }
        }
        before = now;
    }
    CHECK(seen > 10000);
    CHECK(jumps < seen / 1000);
    CHECK(sum / (float)seen < 0.05f);
    terrain_shutdown(&island);
}

/* each band: from this post northwards, this high */
static Terrain ground_in_bands(float sea_level_m, const float (*bands)[2], int32_t count) {
    Terrain t;
    if (!terrain_init(&t, POSTS, POSTS)) {
        return t;
    }
    t.sea_level_m = sea_level_m;
    for (int32_t band = 0; band < count; band++) {
        for (int32_t i = (int32_t)bands[band][0] * POSTS; i < POSTS * POSTS; i++) {
            t.height[i] = bands[band][1];
        }
    }
    terrain_update_height_bounds(&t);
    return t;
}

static SkyAir outline_from(const Terrain *t, float x, float y) {
    static SkyAir air;
    const float ground_m = terrain_height(t, x, y);
    const ViewFrame frame = { .cols = COLS + 1,
                              .rows = ROWS,
                              .focus = { x, y, ground_m },
                              .focus_ground_m = ground_m,
                              .slab_far_y_m = y + SLAB_FAR_M };
    far_land_draw_side(t, &frame, &air);
    return air;
}

/* due north: 80 rows times the tangent of half the angle */
static float row_of_rise(float rise) {
    return HORIZON_ROW - 80 * tanf(atanf(rise) / 2);
}
