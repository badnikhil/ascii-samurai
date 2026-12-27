#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"

#include "gl_studio.h"
#include "glr_gl.h"
#include "look_fixture.h"

#define VILLAGE_AT_M ((Vec2){ 541, 385 }) /* trodden earth, on the island of seed 7 */
#define LAKE_AT_M ((Vec2){ 444, 344 })    /* its shore: she sees herself */
#define IN_LAKE_AT_M ((Vec2){ 448, 341 })
#define SEA_AT_M ((Vec2){ 570, 215 }) /* in the waves */
#define HOLLOW 32.0f

typedef Studio Island;

static bool island_setup(Studio *fixture);
static void lake_shows_her_upside_down(Studio *studio);
static void lake_hides_what_of_her_is_under_it(Studio *studio);
static void there_is_a_sea_and_none_in_the_village(Studio *studio);
static void stand_at(Studio *studio, Vec2 at_m);
static double roughness(const uint8_t *px, PixelBox box);
static double share_of_blue(const uint8_t *px);

static const LookClouds CLEAR = { .share = 0 }; /* or the shadow of one goes over her */

FIXTURE(Studio, meadow_setup, studio_teardown)
FIXTURE(Island, island_setup, studio_teardown)

/* on the ground of the village: no black land, and its signs stay where they are */
TEST_F(Island, ground_is_closed_and_lies_still) {
    stand_at(fixture, VILLAGE_AT_M);
    REQUIRE(take(fixture, (Change){ .no_land = true }, other)); /* no memory for it: plain earth */
    CHECK(share_of_blue(other) < 0.005);
    REQUIRE(take(fixture, (Change){ .clouds = &CLEAR }, whole));
    const Vec3 her = fixture->look.her;
    /* beside her: the well and its shadow are black by right */
    const PixelBox open = box_round(fixture, (Vec3){ her.x - 3.1f, her.y + 0.6f, her.z }, 45);
    int32_t black = 0;
    for (int32_t y = open.top; y < open.bottom; y++) {
        for (int32_t x = open.left; x < open.right; x++) {
            const uint8_t *px = whole + (y * FB_W + x) * 3;
            black +=
                px[0] < 25 && px[1] < 25 && px[2] < 25; /* the night between letters: 14 to 20 */
        }
    }
    CHECK(black < size_of(open) / 100);
    const PixelBox earth = box_round(fixture, (Vec3){ her.x - 2, her.y - 0.5f, her.z }, 15);
    CHECK(roughness(whole, earth) > 5); /* signs lie on it: bare earth is smooth */
    const Input still = input_neutral();
    for (int32_t i = 0; i < SIM_HZ; i++) {
        scene_step(&fixture->scene, &still);
    }
    REQUIRE(take(fixture, (Change){ .clouds = &CLEAR }, other));
    CHECK(changed_in(whole, other, earth) < size_of(earth) / 20);
}

/* one island for them all: it takes seconds to make */
TEST_F(Island, water_of_the_lake_and_of_the_sea) {
    lake_shows_her_upside_down(fixture);
    lake_hides_what_of_her_is_under_it(fixture);
    there_is_a_sea_and_none_in_the_village(fixture);
    CHECK(glr_gl_ok("the island"));
}

/* black is for shadows and gaps: grass in the light is closed, hardly a block of it is hollow */
TEST_F(Studio, meadow_does_not_fall_apart_into_dots) {
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 12.5 * 3600);
    /* without the shade in corners: in so small a picture it finds one behind every blade */
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_CORNERS }, whole));
    int32_t hollow = 0;
    for (int32_t y = 0; y < FB_H / BLOCK_PX; y++) {
        for (int32_t x = 0; x < FB_W / BLOCK_PX; x++) {
            hollow += grey_of_block(whole, x * BLOCK_PX, y * BLOCK_PX) < HOLLOW;
        }
    }
    /* 62 of 9216; 944 with a toe four times as wide */
    /* 20 of 9216 on the Radeon, 29 on the RTX, whose bare soil is darker */
    CHECK(hollow < FB_W * FB_H / (BLOCK_PX * BLOCK_PX) / 100);
}

/* half of the light of the sun, not all of it, and nothing on a clear day */
TEST_F(Studio, clouds_dim_the_land_and_do_not_black_it_out) {
    const LookClouds none = { .share = 0 }, all = { .share = 1 };
    double sunny = 0, shaded = 0;
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 12.5 * 3600);
    REQUIRE(take(fixture, (Change){ .clouds = &none }, whole));
    REQUIRE(take(fixture, (Change){ .clouds = &none, .tricks_off = LOOK_CLOUDS }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
    REQUIRE(take(fixture, (Change){ .clouds = &all }, other));
    for (int32_t i = 0; i < FB_W * FB_H; i++) {
        sunny += pow((double)grey_at(whole, i % FB_W, i / FB_W) / 255, 2.2);
        shaded += pow((double)grey_at(other, i % FB_W, i / FB_W) / 255, 2.2);
    }
    CHECK(shaded < 0.70 * sunny);
    CHECK(shaded > 0.25 * sunny);
}

/* the fronts of the wind come round again after LOOK_AIR_M: nothing may jump there */
TEST_F(Studio, wave_looks_the_same_at_both_ends_of_the_air) {
    const float start_m = 0, end_m = LOOK_AIR_M, elsewhere_m = LOOK_FRONT_M * 1.5f;
    REQUIRE(take(fixture, (Change){ .wave_at_m = &start_m }, whole));
    REQUIRE(take(fixture, (Change){ .wave_at_m = &elsewhere_m }, other));
    const int32_t moved = pixels_apart(whole, other);
    REQUIRE(take(fixture, (Change){ .wave_at_m = &end_m }, other));
    CHECK(moved > FB_W * FB_H / 50);
    CHECK(pixels_apart(whole, other) < moved / 20); /* only what a float rounds */
}

/* the picture takes the length from the simulation: shorter grass, and the same once it is back */
TEST_F(Studio, cut_grass_is_drawn_shorter_until_it_has_grown) {
    Grass *grass = &fixture->scene.sim.grass;
    const size_t cells = (size_t)grass->grid->cols * (size_t)grass->grid->rows;
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    for (size_t i = 0; i < cells; i++) {
        grass->length_cm[i] = (uint8_t)(grass->length_cm[i] / 3);
    }
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
    memcpy(grass->length_cm, grass->max_length_cm, cells);
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

static bool island_setup(Studio *fixture) {
    return studio_setup(fixture, "island");
}

static void lake_shows_her_upside_down(Studio *studio) {
    stand_at(studio, LAKE_AT_M);
    REQUIRE(take(studio, (Change){ .no_image = true }, whole));
    REQUIRE(take(studio, (Change){ 0 }, other));
    REQUIRE(studio->look.has_mirror);
    const Vec3 her = studio->look.her;
    const float chest_m = 2 * studio->look.mirror_m - (her.z + 1.1f);
    const PixelBox image = box_round(studio, (Vec3){ her.x, her.y, chest_m }, 8);
    CHECK(changed_in(whole, other, image) > size_of(image) / 4);
}

static void lake_hides_what_of_her_is_under_it(Studio *studio) {
    stand_at(studio, IN_LAKE_AT_M);
    REQUIRE(take(studio, (Change){ .fresh_down_m = 50 }, whole));
    REQUIRE(take(studio, (Change){ 0 }, other));
    const Vec3 her = studio->look.her;
    const float deep_m = studio->look.mirror_m - her.z;
    CHECK(deep_m > 0.4f);
    const PixelBox legs = box_round(studio, (Vec3){ her.x, her.y, her.z + deep_m / 3 }, 6);
    const PixelBox head = box_round(studio, (Vec3){ her.x, her.y, her.z + 1.45f }, 4);
    /* deep water is about as dark as her skirt: not every pixel shows it */
    CHECK(changed_in(whole, other, legs) > size_of(legs) / 5); /* 66 and 37 of 144 on two cards */
    CHECK(changed_in(whole, other, head) < size_of(head) / 8);
}

static void there_is_a_sea_and_none_in_the_village(Studio *studio) {
    stand_at(studio, SEA_AT_M);
    /* under the plain blue sky: clouds make it grey and green */
    REQUIRE(take(studio, (Change){ .tricks_off = LOOK_SKY, .clouds = &CLEAR }, whole));
    CHECK(share_of_blue(whole) > 0.15);
    stand_at(studio, VILLAGE_AT_M);
    REQUIRE(take(studio, (Change){ 0 }, whole));
    CHECK(share_of_blue(whole) < 0.02);
}

/* and the camera comes to rest */
static void stand_at(Studio *studio, Vec2 at_m) {
    const Input still = input_neutral();
    sim_place_hero(&studio->scene.sim, at_m);
    for (int32_t i = 0; i < 3 * SIM_HZ; i++) {
        scene_step(&studio->scene, &still);
    }
}

/* how much the green of a pixel differs from that of the next one, on average, of 255 */
static double roughness(const uint8_t *px, PixelBox box) {
    double sum = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const size_t at = (size_t)(y * FB_W + x) * 3 + 1;
            sum += abs(px[at] - px[at + 3]);
        }
    }
    return sum / size_of(box);
}

static double share_of_blue(const uint8_t *px) {
    int32_t blue = 0;
    for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
        blue += px[i * 3 + 2] > px[i * 3] + 20;
    }
    return (double)blue / (FB_W * FB_H);
}
