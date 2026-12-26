#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "gl_studio.h"
#include "lane_set.h"
#include "look_fixture.h"

#define DOWNPOUR_MM_H 20.0f

/* Rain changes one pixel in so many at the least. So small a picture has letters of four pixels,
 * and one card draws their strokes three times as wide as another: 1 in 5 or 1 in 16. */
#define RAIN_SHARE 30

static bool take_rain(Studio *studio, Change change);
static void rain_mask(uint8_t *out);
static double to_the_right(const uint8_t *from, const uint8_t *to, CellPos off);
static void flood(Studio *studio, Vec2 at, uint16_t mm);
static int32_t blue_in(const uint8_t *picture, PixelBox box);
static double redness_of_change(PixelBox box);

FIXTURE(Studio, meadow_setup, studio_teardown)
FIXTURE(Lane, lane_setup, studio_teardown)

TEST_F(Lane, rain_is_in_the_picture_and_falls_between_two_steps) {
    static uint8_t earlier[FB_W * FB_H * 3];
    const PixelBox all = { 0, 0, FB_W, FB_H };
    REQUIRE(take_rain(fixture, (Change){ .back = 0.8f }));
    CHECK(changed_in(whole, other, all) > FB_W * FB_H / 50);
    memcpy(earlier, other, sizeof earlier);
    REQUIRE(take_rain(fixture, (Change){ .back = 0.2f }));
    CHECK(changed_in(earlier, other, all) > changed_in(whole, other, all) / 2);
}

/* the letters lie as the drops fly, `\\` to the right and `/` to the left, and there they go */
TEST_F(Lane, streaks_lie_and_fly_the_same_way) {
    static uint8_t later[FB_W * FB_H * 3];
    fixture->scene.orbit.distance_m = fixture->scene.orbit.wanted_m = 7;
    fixture->scene.orbit.prev_distance_m = 7;
    REQUIRE(take_rain(fixture, (Change){ .tricks_off = LOOK_GLOW }));
    const Vec3 right = fixture->look.camera.right;
    for (float slant = -0.38f; slant < 1; slant += 0.76f) {
        fixture->scene.sim.rain.slant = (Vec2){ right.x * slant, right.y * slant };
        REQUIRE(take_rain(fixture, (Change){ .tricks_off = LOOK_GLOW }));
        rain_mask(later);
        const double lies = to_the_right(later, later, (CellPos){ 1, 3 });
        REQUIRE(take_rain(fixture, (Change){ .back = 0.5f, .tricks_off = LOOK_GLOW }));
        rain_mask(whole);
        const double flies = to_the_right(whole, later, (CellPos){ 2, 5 });
        CHECK(lies * (double)slant > 0.01);
        CHECK(flies * (double)slant > 0.01);
    }
}

/* it falls on nothing but what lies north of the house, which hides it */
TEST_F(Lane, rain_behind_the_house_is_not_seen_through_it) {
    Rain *rain = &fixture->scene.sim.rain;
    const Vec2 lane = LANE_AT_M;
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    const PixelBox house = box_round(fixture, (Vec3){ lane.x - 4.5f, lane.y + 4.2f, 3.45f }, 15);
    const int32_t seen = changed_in(whole, other, house);
    CHECK(seen > size_of(house) / RAIN_SHARE);
    for (int32_t i = 0; i < RAIN_CELLS * RAIN_CELLS; i++) {
        const int32_t iy = rain->first_iy + ((i / RAIN_CELLS - rain->first_iy) & (RAIN_CELLS - 1));
        const bool is_behind = (float)iy * RAIN_CELL_M > lane.y + LANE_HOUSE_NORTH_M + 0.2f;
        rain->highest_m[i] = is_behind ? 0 : 100;
        rain->floor_surface[i] = RAIN_ON_GROUND; /* over solid things the set says how high */
    }
    rain->cover_count = 0; /* no drips */
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    CHECK(changed_in(whole, other, house) < seen / 4); /* one close to the eye */
}

/* the sim's solid things have flat tops, here all of them too high for rain; the drawn roof counts
 */
TEST_F(Lane, drops_burst_on_the_things_as_they_are_drawn) {
    Rain *rain = &fixture->scene.sim.rain;
    const Vec2 lane = LANE_AT_M;
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    const PixelBox roof = box_round(fixture, (Vec3){ lane.x - 4.5f, lane.y + 4.2f, 3.45f }, 15);
    for (int32_t i = 0; i < RAIN_CELLS * RAIN_CELLS; i++) {
        rain->floor_m[i] = rain->highest_m[i] = 100;
        rain->floor_surface[i] = RAIN_ON_SOLID;
    }
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    CHECK(changed_in(whole, other, roof) > 25);
    CHECK(changed_in(whole, other, box_round(fixture, (Vec3){ lane.x, lane.y - 2, 0 }, 15)) < 15);
}

TEST_F(Lane, lamps_light_the_drops) {
    const PixelBox all = { 0, 0, FB_W, FB_H };
    go_to_hour(fixture, 22);
    REQUIRE(take_rain(fixture, (Change){ .no_lamps = true }));
    const double dark = redness_of_change(all);
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    /* 1.01; 0.85 when the drops ignore the lamps, for then they hide ground that the lamps redden
     */
    CHECK(redness_of_change(all) > 0.93 * dark);
}

/* to the rain the pond is ground; were it water as deep under the land, nothing would change */
TEST_F(Lane, rain_on_the_pond_is_rain_on_water) {
    static uint8_t on_ground[FB_W * FB_H * 3];
    Rain *rain = &fixture->scene.sim.rain;
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    memcpy(on_ground, other, sizeof on_ground);
    const Vec4 pond = fixture->look.set.pond;
    const Vec3 set = fixture->look.set.at;
    const PixelBox box = box_round(fixture, (Vec3){ set.x + pond.x, set.y + pond.y, set.z }, 30);
    memset(rain->floor_surface, RAIN_ON_WATER, sizeof rain->floor_surface);
    for (int32_t i = 0; i < RAIN_CELLS * RAIN_CELLS; i++) {
        rain->highest_m[i] -= rain->floor_m[i] >= rain->cover_m[i] ? 0.05f : 0; /* WATER_M */
    }
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    CHECK(changed_in(whole, other, box) > size_of(box) / RAIN_SHARE);
    CHECK(changed_in(on_ground, other, box) < 20);
}

/* the ground opens on water, which is blue at night and gives the lamps back */
TEST_F(Lane, a_puddle_is_water_that_mirrors_the_lamps) {
    static uint8_t unlit[FB_W * FB_H * 3];
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 0);
    const Vec2 lane = LANE_AT_M;
    const Vec2 at = { lane.x - 0.4f,
                      lane.y + 1.8f }; /* nothing lit is mirrored here but the lamps themselves */
    flood(fixture, at, 0);
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GLOW }, whole));
    const PixelBox box = box_round(fixture, (Vec3){ at.x, at.y, fixture->look.set.at.z }, 8);
    flood(fixture, at, 10);
    REQUIRE(take(fixture, (Change){ .no_lamps = true, .tricks_off = LOOK_GLOW }, unlit));
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_GLOW }, other));
    CHECK(changed_in(whole, other, box) > size_of(box) / 2);
    CHECK(changed_in(unlit, other, box) > size_of(box) / RAIN_SHARE);
    /* the water by itself: the dark house stands in it */
    REQUIRE(take(fixture, (Change){ .no_lamps = true, .tricks_off = LOOK_RAYS }, unlit));
    CHECK(blue_in(unlit, box) > size_of(box) / 2);
}

/* the land is drawn in rings, and here a coarse one goes on under the edge of the finer one */
TEST_F(Lane, a_puddle_shows_no_second_land_under_the_first) {
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 0);
    const Vec2 lane = LANE_AT_M;
    const Vec2 at = { lane.x - 6.3f, lane.y };
    flood(fixture, at, 10);
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, whole));
    const PixelBox box = box_round(fixture, (Vec3){ at.x, at.y, fixture->look.set.at.z }, 5);
    CHECK(blue_in(whole, box) > size_of(box) * 3 / 4);
}

TEST_F(Lane, eaves_drip_in_the_picture) {
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    memcpy(whole, other, sizeof whole);
    fixture->scene.sim.rain.cover_count = 0; /* what lies under them is kept in the map */
    static uint8_t dry[FB_W * FB_H * 3];
    memcpy(dry, whole, sizeof dry);
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    CHECK(changed_in(dry, other, (PixelBox){ 0, 0, FB_W, FB_H }) > 100);
}

/* the ground in the picture is nearly 30 m wide */
TEST_F(Studio, rain_reaches_every_corner_from_far_away) {
    fixture->scene.orbit.distance_m = fixture->scene.orbit.wanted_m = 40;
    fixture->scene.orbit.prev_distance_m = 40;
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    const int32_t all = changed_in(whole, other, (PixelBox){ 0, 0, FB_W, FB_H });
    for (int32_t corner = 0; corner < 4; corner++) {
        const int32_t left = corner % 2 * (FB_W - FB_W / 8), top = corner / 2 * (FB_H - FB_H / 8);
        const PixelBox box = { left, top, left + FB_W / 8, top + FB_H / 8 };
        CHECK(changed_in(whole, other, box) > all / 64 / 4); /* a quarter of the average */
    }
}

/* `whole` is the moment without rain, `other` with it */
static bool take_rain(Studio *studio, Change change) {
    Rain *rain = &studio->scene.sim.rain;
    if (!rain->has_map) {
        const Input still = input_neutral();
        scene_hold_rain(&studio->scene, DOWNPOUR_MM_H);
        scene_step(&studio->scene, &still);
    }
    rain->rate_mm_h = 0;
    const bool is_taken = take(studio, change, whole);
    rain->rate_mm_h = DOWNPOUR_MM_H;
    return is_taken && take(studio, change, other);
}

/* 1 in each pixel that rain has changed */
static void rain_mask(uint8_t *out) {
    for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
        out[i] = memcmp(whole + i * 3, other + i * 3, 3) != 0;
    }
}

/* how much oftener a pixel of `from` finds one of `to` so far below it and to the right than as far
 * to the left; 0 to 1 */
static double to_the_right(const uint8_t *from, const uint8_t *to, CellPos off) {
    double right = 0, left = 0;
    for (int32_t y = 0; y < FB_H - off.row; y++) {
        for (int32_t x = off.col; x < FB_W - off.col; x++) {
            const uint8_t *below = to + (y + off.row) * FB_W + x;
            right += from[y * FB_W + x] && below[off.col];
            left += from[y * FB_W + x] && below[-off.col];
        }
    }
    return (right - left) / (right + left + 1);
}

/* red over blue of what rain makes brighter */
static void flood(Studio *studio, Vec2 at, uint16_t mm) {
    Puddles *puddles = &studio->scene.sim.puddles;
    for (float y = -0.8f; y <= 0.8f; y += GROUND_CELL_M) {
        for (float x = -0.8f; x <= 0.8f; x += GROUND_CELL_M) {
            const Vec2 cell = { at.x + x, at.y + y };
            puddles->water[ground_index_at(puddles->grid, cell)] =
                (uint16_t)(PUDDLES_SKIN + mm * PUDDLES_UNITS_PER_MM);
        }
    }
}

/* pixels of the blue of a puddle; land at night is black or grey */
static int32_t blue_in(const uint8_t *picture, PixelBox box) {
    int32_t blue = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const uint8_t *px = picture + (size_t)(y * FB_W + x) * 3;
            blue += px[2] >= px[0] + 6;
        }
    }
    return blue;
}

static double redness_of_change(PixelBox box) {
    double red = 0, blue = 1;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const uint8_t *dry = whole + (size_t)(y * FB_W + x) * 3;
            const uint8_t *wet = other + (size_t)(y * FB_W + x) * 3;
            red += wet[0] > dry[0] ? wet[0] - dry[0] : 0;
            blue += wet[2] > dry[2] ? wet[2] - dry[2] : 0;
        }
    }
    return red / blue;
}
