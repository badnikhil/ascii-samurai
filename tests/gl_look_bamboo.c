/* The bamboo in the 3D picture: that all its parts are there and that it does not jump about. */
#include <string.h>

#include "check.h"
#include "gl_studio.h"

typedef Studio Grove;
static bool grove_setup(Studio *fixture);
static void stand_at(Studio *studio, Vec2 at_m);
FIXTURE(Grove, grove_setup, studio_teardown)

static void without_bamboo(LookScene *look) {
    for (int32_t i = 0; i < BAMBOO_GROUPS; i++) {
        look->bamboo.group[i].count = 0;
    }
}

static void without_shadows(LookScene *look) {
    look->bamboo.group[BAMBOO_SHADES_NEAR].count = 0;
    look->bamboo.group[BAMBOO_SHADES_FAR].count = 0;
}

static void without_straw(LookScene *look) {
    look->bamboo.fallen = NULL;
    look->bamboo.planted_hash ^= 1;
}

TEST_F(Grove, bamboo_is_in_the_picture_and_leaves_no_trace_when_it_is_gone) {
    REQUIRE(take(fixture, (Change){ .edit = without_bamboo }, whole));
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
    REQUIRE(take(fixture, (Change){ .edit = without_bamboo }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Grove, bamboo_throws_shadows_and_stands_on_straw) {
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .edit = without_shadows }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
    REQUIRE(take(fixture, (Change){ .edit = without_straw }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
}

/* the crowns bare but for the last hundredth of each */
static void without_leaves(LookScene *look) {
    const LookCulms seen = look->bamboo.group[BAMBOO_IN_SIGHT];
    for (int32_t i = seen.first; i < seen.first + seen.count; i++) {
        look->bamboo.culms[i].leaf_from = 0.99f;
    }
}

/* one low culm and nothing else, on a tenth of the way from the lens to her */
static void one_before_the_lens(LookScene *look) {
    const Vec3 at = vec3_add(vec3_scale(look->camera.eye, 0.9f), vec3_scale(look->her, 0.1f));
    without_bamboo(look);
    look->bamboo.group[BAMBOO_IN_SIGHT].count = 1;
    look->bamboo.culms[look->bamboo.group[BAMBOO_IN_SIGHT].first] =
        (LookCulm){ .foot = vec3_sub(at, look->origin), .height_m = 1, .radius_m = 0.07f };
}

TEST_F(Grove, no_bamboo_right_before_the_lens) {
    REQUIRE(take(fixture, (Change){ .edit = without_bamboo }, whole));
    REQUIRE(take(fixture, (Change){ .edit = one_before_the_lens }, other));
    CHECK(pixels_apart(whole, other) < 200); /* what lies on the ground under it */
}

TEST_F(Grove, bamboo_has_leaves) {
    stand_at(fixture, (Vec2){ 438, 450 }); /* where the crowns hang low into the picture */
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .edit = without_leaves }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 9); /* twigs alone: a seventeenth */
}

/* The front of a gust turns the leaves up, it does not move them: at the pixels of the bamboo the
 * picture has it in both moments. */
TEST_F(Grove, front_of_a_gust_does_not_whip_the_bamboo) {
    static uint8_t bare[FB_W * FB_H * 3], is_bamboo[FB_W * FB_H];
    const float WAVE_M[] = { 0, LOOK_FRONT_M * 1.5f };
    int32_t all = 0, moved = 0;
    for (int32_t moment = 0; moment < 2; moment++) {
        const float *at_m = &WAVE_M[moment];
        REQUIRE(take(fixture, (Change){ .wave_at_m = at_m, .edit = without_bamboo }, bare));
        REQUIRE(take(fixture, (Change){ .wave_at_m = at_m }, whole));
        for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
            const bool is_there = memcmp(bare + i * 3, whole + i * 3, 3) != 0;
            moved += moment == 1 && is_there != is_bamboo[i];
            all += is_there;
            is_bamboo[i] = is_there;
        }
    }
    CHECK(moved < all / 2 / 50);
}

static bool grove_setup(Studio *fixture) {
    if (!studio_setup(fixture, "bamboo")) {
        return false;
    }
    stand_at(fixture, (Vec2){ 445.5f, 421.0f }); /* deep in the grove */
    return true;
}

static void stand_at(Studio *studio, Vec2 at_m) {
    const Input still = input_neutral();
    sim_place_hero(&studio->scene.sim, at_m);
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {
        scene_step(&studio->scene, &still);
    }
}
