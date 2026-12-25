/* The 3D picture on the graphics card: that it is there, that the same moment gives the same
 * picture, and that every trick can be left out on its own. Not how it looks. */
#include "check.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gl_studio.h"
#include "glr_gl.h"
#include "lane_set.h"
#include "look_scene.h"
#include "look_tricks.h"

#define CUT_STEPS 20 /* of the draw cut: its arc is at its brightest */
#define NIGHT_H 23
#define DOWNPOUR_MM_H 20.0f
#define WATER_UNDER_M 0.05f               /* WATER_M in common.glsl */
#define GLOW 8                            /* of 255: a light thing brightens all round it by less */
#define VILLAGE_AT_M ((Vec2){ 541, 385 }) /* trodden earth, on the island of seed 7 */
#define LAKE_AT_M ((Vec2){ 444, 344 })    /* its shore: she sees herself */
#define IN_LAKE_AT_M ((Vec2){ 448, 341 })
#define SEA_AT_M ((Vec2){ 570, 215 }) /* in the waves */
/* Rain changes one pixel in so many at the least. So small a picture has letters of four pixels,
 * and one card draws their strokes three times as wide as another: 1 in 5 or 1 in 16. */
#define RAIN_SHARE 30
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define DIM 24.0f /* of 255 */
#define BRIGHT 110.0f
#define HOLLOW 32.0f
#define BLOCK_PX 5 /* as 16 in a picture 1080 high */
#define HER_PX 130 /* she, her glow and her picture in the pond: so far to each side at 11 m */
#define UNLIT 3    /* of 255 */

typedef struct { /* the last ones not included */
    int32_t left, top, right, bottom;
} PixelBox;

static void go_to_hour(Studio *studio, double hour);
static bool meadow_setup(Studio *fixture);
static bool lane_setup(Studio *fixture);
static bool island_setup(Studio *fixture);
static void stand_at(Studio *studio, Vec2 at_m);
static void lake_shows_her_upside_down(Studio *studio);
static void lake_hides_what_of_her_is_under_it(Studio *studio);
static void there_is_a_sea_and_none_in_the_village(Studio *studio);
static double roughness(const uint8_t *px, PixelBox box);
static double share_of_blue(const uint8_t *px);
static bool take_rain(Studio *studio, Change change);
static int32_t size_of(PixelBox box);
static int32_t changed_in(const uint8_t *a, const uint8_t *b, PixelBox box);
static PixelBox box_round(const Studio *studio, Vec3 at, int32_t half_px);
static void rain_mask(uint8_t *out);
static void turn_to_camera(Studio *studio, float yaw_rad, float pitch_rad, float distance_m);
static int32_t shining_in(const uint8_t *px, PixelBox box);
static int32_t lit_in(const uint8_t *px, PixelBox box);
static int32_t sum_in(const uint8_t *px, PixelBox box, int32_t channel);
static int32_t brighter_in(const uint8_t *a, const uint8_t *b, PixelBox box);
static float grey_at(const uint8_t *px, int32_t x, int32_t y);
static float grey_of_block(const uint8_t *px, int32_t left, int32_t top);
static bool is_inside(PixelBox box, int32_t x, int32_t y);
static double to_the_right(const uint8_t *from, const uint8_t *to, CellPos off);
static double redness_of_change(PixelBox box);
static int32_t blue_in(const uint8_t *picture, PixelBox box);
static void flood(Studio *studio, Vec2 at, uint16_t mm);
static double red_in(const uint8_t *px, PixelBox box);
static PixelBox box_at(const Studio *studio, Vec2 lane, float up_m, int32_t half_px);
static void place_her(Studio *studio, Vec2 lane);

FIXTURE(Studio, meadow_setup, studio_teardown)
typedef Studio Lane;
FIXTURE(Lane, lane_setup, studio_teardown)
typedef Studio Island;
FIXTURE(Island, island_setup, studio_teardown)

TEST_F(Studio, same_moment_gives_the_same_picture) {
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_RIM },
                 other)); /* another one in between leaves no trace */
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
    int32_t lit = 0;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
        lit += whole[i] > 40;
    }
    CHECK(lit > FB_W * FB_H / 10); /* the rest is black between the strokes */
}

TEST_F(Studio, every_trick_can_be_left_out_alone_and_does_something) {
    Input in = input_neutral();
    in.pressed[ACT_ATTACK] = true;
    for (int32_t i = 0; i < CUT_STEPS; i++) { /* she cuts, or there is no arc to leave out */
        scene_step(&fixture->scene, &in);
        in.pressed[ACT_ATTACK] = false;
    }
    const LookClouds fair = { { 0, 0 }, 0.5f };
    REQUIRE(take(fixture, (Change){ .clouds = &fair }, whole));
    for (int32_t i = 0; i < LOOK_TRICK_COUNT; i++) {
        if (1u << i == LOOK_AIR) { /* only round a lamp: damp_air_shines_round_a_lantern */
            continue;
        }
        REQUIRE(take(fixture, (Change){ .tricks_off = 1u << i, .clouds = &fair }, other));
        const int32_t apart = pixels_apart(whole, other);
        if (apart == 0) {
            printf("    without %s nothing changes\n", look_trick_name(i));
        }
        CHECK(apart > 0);
    }
}

/* it takes light and gives none; what it takes from her is only the glow of the world on her */
TEST_F(Studio, dimming_darkens_the_world_and_not_her) {
    fixture->scene.blow.breath_steps = 25;
    REQUIRE(take(fixture, (Change){ .no_dim = true }, whole));
    REQUIRE(take(fixture, (Change){ 0 }, other));
    int64_t was = 0, is = 0;
    int32_t brighter = 0;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
        was += whole[i];
        is += other[i];
        brighter += other[i] > whole[i] + 1;
    }
    CHECK_INT(brighter, 0);
    CHECK(is < was * 3 / 4);
    const Vec3 breast = vec3_add(fixture->look.her, (Vec3){ 0, 0, 1.15f });
    const PixelBox her = box_round(fixture, breast, 3);
    CHECK_INT(changed_in(whole, other, her), 0);
}

/* Every shader of the world has to multiply its finished colour by world_left(). With nothing left
 * of its light only she is seen, in every scene there is: what still shines belongs to a shader
 * that forgot. By day, or the lamps would burn on. */
TEST(nothing_of_the_world_shines_when_it_is_all_dark) {
    static Studio studio;
    for (int32_t i = 0; i < scene_count(); i++) {
        memset(&studio, 0, sizeof studio);
        if (!studio_setup(&studio, scene_at(i)->name)) {
            return; /* no display, or it has failed already */
        }
        turn_to_camera(&studio, studio.scene.orbit.yaw_rad, 0.75f, 11);
        /* in the middle, also where the scene has the camera look past her */
        orbit_come_to(&studio.scene.orbit, sim_hero_motion(&studio.scene.sim).pos);
        /* farther than 11 m: the sword she has stopped is hers too */
        studio.scene.orbit.distance_m = studio.scene.orbit.prev_distance_m = 14;
        REQUIRE(take(&studio, (Change){ 0 }, whole));
        REQUIRE(take(&studio, (Change){ .all_dark = true }, other));
        const PixelBox left = { 0, 0, FB_W / 2 - HER_PX, FB_H };
        const PixelBox right = { FB_W / 2 + HER_PX, 0, FB_W, FB_H };
        const int32_t shine = lit_in(other, left) + lit_in(other, right);
        if (shine > 0) {
            printf("    %s: %d pixels shine\n", scene_at(i)->name, shine);
        }
        CHECK_INT(shine, 0);
        CHECK(lit_in(whole, left) + lit_in(whole, right) > FB_W * FB_H / 10);
        studio_teardown(&studio);
    }
}

/* and those that no picture of a test shows: a new file in assets/look counts by itself */
TEST(every_shader_of_the_world_knows_the_dimming) {
    static const char *const NOT_THE_WORLD[] = {
        "blow.glsl",        "develop.glsl",     "glow.glsl",        "her.glsl",    "overlay.glsl",
        "her_under.glsl",   "stuff.glsl",       "letter_ramp.glsl", "strewn.glsl", "lamps.glsl",
        "lamp_ground.glsl", "lamp_shadow.glsl", "letter_lamps.glsl",
        "meadow.glsl", "falling_water.glsl"
    };
    static char text[1 << 16];
    DIR *folder = opendir("assets/look");
    REQUIRE(folder);
    int32_t count = 0;
    for (const struct dirent *entry; (entry = readdir(folder));) {
        bool is_world = strstr(entry->d_name, ".glsl") != NULL;
        for (size_t i = 0; i < sizeof NOT_THE_WORLD / sizeof NOT_THE_WORLD[0]; i++) {
            is_world = is_world && strcmp(entry->d_name, NOT_THE_WORLD[i]) != 0;
        }
        if (!is_world) {
            continue;
        }
        char path[300];
        snprintf(path, sizeof path, "assets/look/%s", entry->d_name);
        FILE *file = fopen(path, "rb");
        REQUIRE(file);
        text[fread(text, 1, sizeof text - 1, file)] = '\0';
        fclose(file);
        if (!strstr(text, "world_left(")) {
            printf("    %s does not multiply by world_left()\n", path);
        }
        CHECK(strstr(text, "world_left("));
        count++;
    }
    closedir(folder);
    CHECK(count >= 9);
}

/* an L is no letter of hers, but it tells left from right and above from below */
TEST_F(Studio, letters_of_a_blow_are_not_mirrored) {
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    const Vec3 eye = fixture->look.camera.eye, to_eye = vec3_norm(vec3_sub(eye, fixture->look.her));
    const Vec3 at = vec3_add(fixture->look.her, vec3_scale(to_eye, 3));
    const Vec3 right = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, to_eye));
    for (int32_t side = -1; side <= 1; side += 2) { /* whichever way she cut */
        const Vec3 along = vec3_scale(right, 0.5f * (float)side);
        const BlowLetter letter = { .pos = vec3_sub(at, fixture->look.origin),
                                    .along = along,
                                    .over = vec3_cross(to_eye, right),
                                    .light = 1,
                                    .white = 1,
                                    .glyph = 'L' - ' ' };
        REQUIRE(take(fixture, (Change){ .letter = &letter }, other));
        const PixelBox box = box_round(fixture, at, 60);
        const int32_t x = (box.left + box.right) / 2, y = (box.top + box.bottom) / 2;
        const PixelBox above_left = { box.left, box.top, x, y },
                       above_right = { x, box.top, box.right, y };
        const PixelBox below_right = { x, y, box.right, box.bottom };
        const int32_t left = brighter_in(other, whole, above_left);
        CHECK(left > 50);
        CHECK(left > 2 * brighter_in(other, whole, above_right));
        CHECK(brighter_in(other, whole, below_right) > 2 * brighter_in(other, whole, above_right));
    }
}

/* by night: each of them, open; and shut there is next to nothing left of the light */
TEST_F(Studio, her_eyes_shine_and_shut) {
    const float open = 1, shut = 0;
    scene_start_at(&fixture->scene, SOLSTICE_DAY, NIGHT_H * 3600);
    turn_to_camera(fixture, fixture->scene.orbit.yaw_rad, 0.75f, 4);
    REQUIRE(take(fixture, (Change){ .eyes_open = &open }, whole));
    REQUIRE(take(fixture, (Change){ .eyes_open = &shut }, other));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        const PixelBox eye = box_round(fixture, fixture->look.eyes[side], 7);
        const int32_t shine = shining_in(whole, eye);
        CHECK(shine > 18); /* 23 to 33 on two cards; 4 or 5 are left of the lids */
        CHECK(shining_in(other, eye) < shine / 3);
    }
    /* two lights, not one: between them is skin, and no blue haze */
    const Vec3 middle = vec3_lerp(fixture->look.eyes[0], fixture->look.eyes[1], 0.5f);
    const PixelBox between = box_round(fixture, middle, 3);
    CHECK(sum_in(whole, between, 0) > sum_in(whole, between, 2));
}

/* she stands at the pond and looks over it, without a koi that swims across; the ripples tear a
 * picture, so it is several */
TEST_F(Lane, her_eyes_shine_in_the_pond) {
    const float open = 1, shut = 0;
    const Input still = input_neutral();
    int32_t shine = 0, left = 0;
    for (int32_t i = 0; i < 6; i++) {
        turn_to_camera(fixture, (115 + 2 * (float)i) * PI_F / 180, 25 * PI_F / 180, 16);
        REQUIRE(take(fixture, (Change){ .no_koi = true, .eyes_open = &open }, whole));
        REQUIRE(take(fixture, (Change){ .no_koi = true, .eyes_open = &shut }, other));
        const Vec2 lane = LANE_AT_M;
        const Vec4 pond = LANE_POND_M;
        const float water_m =
            terrain_height(fixture->look.terrain, lane.x + pond.x, lane.y + pond.y) - WATER_UNDER_M;
        Vec3 eyes = vec3_lerp(fixture->look.eyes[0], fixture->look.eyes[1], 0.5f);
        eyes.z = 2 * water_m - eyes.z;
        const PixelBox box = box_round(fixture, eyes, 14);
        shine += brighter_in(whole, other, box);
        left += brighter_in(other, whole, box);
        for (int32_t k = 0; k < 10; k++) {
            scene_step(&fixture->scene, &still);
        }
    }
    CHECK(shine > 6); /* 12, two in each */
    CHECK(left < shine / 3);
}

/* on the ground of the village: no black land, and its signs stay where they are */
TEST_F(Island, ground_is_closed_and_lies_still) {
    stand_at(fixture, VILLAGE_AT_M);
    REQUIRE(take(fixture, (Change){ .no_land = true }, other)); /* no memory for it: plain earth */
    CHECK(share_of_blue(other) < 0.005);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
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
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(changed_in(whole, other, earth) < size_of(earth) / 20);
}

/* one island for them all: it takes seconds to make */
TEST_F(Island, water_of_the_lake_and_of_the_sea) {
    lake_shows_her_upside_down(fixture);
    lake_hides_what_of_her_is_under_it(fixture);
    there_is_a_sea_and_none_in_the_village(fixture);
    CHECK(glr_gl_ok("the island"));
}

/* `whole` is without the toe */
TEST_F(Studio, dim_signs_sink_into_black_and_bright_ones_stay) {
    static const double HOURS[] = { 12.5, 0 };
    for (size_t h = 0; h < ARRAY_LEN(HOURS); h++) {
        double dim[2] = { 0 }, bright[2] = { 0 };
        scene_start_at(&fixture->scene, SOLSTICE_DAY, HOURS[h] * 3600);
        REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_TOE }, whole));
        REQUIRE(take(fixture, (Change){ 0 }, other));
        for (int32_t i = 0; i < FB_W * FB_H; i++) {
            const float was = grey_at(whole, i % FB_W, i / FB_W);
            double *sum = was < DIM ? dim : was > BRIGHT ? bright : NULL;
            if (sum) {
                sum[0] += (double)was;
                sum[1] += (double)grey_at(other, i % FB_W, i / FB_W);
            }
        }
        CHECK(dim[1] < 0.65 * dim[0]);
        CHECK(bright[1] > 0.98 * bright[0]);
        CHECK(bright[1] < 1.15 * bright[0]);
    }
}

/* black is for shadows and gaps: grass in the light is closed, hardly a block of it is hollow */
TEST_F(Studio, meadow_does_not_fall_apart_into_dots) {
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 12.5 * 3600);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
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
    const LookClouds none = { { 0, 0 }, 0 }, all = { { 0, 0 }, 1 };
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

/* With the scarf: 0.81 at night, 0.94 by day. Before, a glint on her hair made it 1.17 and 1.33. */
TEST_F(Lane, she_is_among_the_brightest_at_every_hour) {
    static const double HOURS[] = { 9, 12.5, 20, 23 };
    for (size_t h = 0; h < ARRAY_LEN(HOURS); h++) {
        scene_start_at(&fixture->scene, SOLSTICE_DAY, HOURS[h] * 3600);
        REQUIRE(take(fixture, (Change){ 0 }, whole));
        const Vec3 feet = fixture->look.her;
        const PixelBox her = box_round(fixture, (Vec3){ feet.x, feet.y, feet.z + 1.0f }, 26);
        float hers = 0, rest = 0;
        for (int32_t y = 0; y + BLOCK_PX <= FB_H; y++) {
            for (int32_t x = 0; x + BLOCK_PX <= FB_W; x++) {
                float *most = is_inside(her, x, y) ? &hers : &rest;
                *most = fmaxf(*most, grey_of_block(whole, x, y));
            }
        }
        CHECK(hers > 0.75f * rest);
    }
}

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
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    const Vec3 right = fixture->look.camera.right;
    for (float slant = -0.38f; slant < 1; slant += 0.76f) {
        fixture->scene.sim.rain.slant = (Vec2){ right.x * slant, right.y * slant };
        REQUIRE(take_rain(fixture, (Change){ 0 }));
        rain_mask(later);
        const double lies = to_the_right(later, later, (CellPos){ 1, 3 });
        REQUIRE(take_rain(fixture, (Change){ .back = 0.5f }));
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
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    const PixelBox box = box_round(fixture, (Vec3){ at.x, at.y, fixture->look.set.at.z }, 8);
    flood(fixture, at, 10);
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, unlit));
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(changed_in(whole, other, box) > size_of(box) / 2);
    CHECK(changed_in(unlit, other, box) > size_of(box) / RAIN_SHARE);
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

TEST_F(Studio, flat_picture_is_the_same_before_and_after_the_3d_one) {
    grid_put(&fixture->hud, (CellPos){ 5, 5 }, cell_glyph('A', (Rgb){ 255, 255, 255 }));
    fixture->picture.look = NULL;
    glr_draw(&fixture->picture);
    REQUIRE(read_picture(whole));
    fixture->picture.look = &fixture->look;
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 10);
    fixture->picture.look = NULL;
    glr_draw(&fixture->picture);
    REQUIRE(read_picture(other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Lane, picture_in_the_pond_leaves_the_rest_as_it_was) {
    REQUIRE(take(fixture, (Change){ .no_pond = true }, whole));
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > 0);
    REQUIRE(take(fixture, (Change){ .no_pond = true }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

/* one top of cut grass in the air a metre before her: a few letters, and only there */
TEST_F(Studio, cut_top_in_the_air_is_drawn) {
    Sim *sim = &fixture->scene.sim;
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    Clipping piece = { .at = sim->world.ents[sim->hero_entity].pos,
                       .way = { 1, 0, 0 },
                       .length_m = 0.5f };
    piece.at.y -= 1;
    piece.at.z += 1;
    clippings_add(&sim->clippings, &piece);
    REQUIRE(take(fixture, (Change){ 0 }, other));
    const int32_t apart = pixels_apart(whole, other);
    CHECK(apart > 0);
    CHECK(apart < FB_W * FB_H / 50);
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

/* by day and with the evening's fireflies put in by hand: both show, and leave no trace */
TEST_F(Lane, koi_and_fireflies_are_in_the_picture_and_nowhere_else) {
    REQUIRE(take(fixture, (Change){ .no_koi = true }, whole));
    REQUIRE(take(fixture, (Change){ 0 }, other));
    const int32_t of_koi = pixels_apart(whole, other);
    REQUIRE(take(fixture, (Change){ .no_koi = true, .a_firefly = true }, other));
    const int32_t of_a_fly = pixels_apart(whole, other);
    printf("    koi change %d pixels, a firefly %d\n", of_koi, of_a_fly);
    CHECK(of_koi > 100 && of_koi < FB_W * FB_H / 10);
    CHECK(of_a_fly > 4 && of_a_fly < FB_W * FB_H / 10);
    REQUIRE(take(fixture, (Change){ .no_koi = true }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Lane, lamps_leave_the_day_as_it_is) {
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Lane, lamps_shine_and_throw_shadows_in_the_evening) {
    go_to_hour(fixture, 22);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
    REQUIRE(take(fixture, (Change){ .no_lamp_shadows = true }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 50);
}

/* What the lamps see is kept from picture to picture: it must be drawn anew when they swing. A
 * studio that has only seen the later moment tells what is right. */
TEST_F(Lane, shadows_of_a_lantern_are_not_those_of_another_moment) {
    const Change later = { .later_s = 0.8f };
    static uint8_t fresh[FB_W * FB_H * 3];
    for (int32_t round = 0; round < 2; round++) {
        if (round > 0) {
            studio_teardown(fixture);
            memset(fixture, 0, sizeof *fixture);
            REQUIRE(lane_setup(fixture));
        }
        go_to_hour(fixture, 22);
        wind_set_mean(&fixture->scene.sim.wind, (Vec2){ 14, 6 });
        const Input still = input_neutral();
        for (int32_t i = 0; i < SIM_HZ; i++) { /* the lamps feel it from the next step on */
            scene_step(&fixture->scene, &still);
        }
        if (round == 0) {
            REQUIRE(take(fixture, (Change){ 0 }, whole));
        }
        REQUIRE(take(fixture, later, round > 0 ? fresh : other));
    }
    CHECK(pixels_apart(whole, fresh) > 1000);
    /* a lamp may sway a little before it is drawn anew: 294; 10033 when it never is */
    CHECK(pixels_apart(other, fresh) < 2000);
}

static const Vec2 STONE_LANTERN = { 2.55f, 0.15f }; /* LANE_LANTERN_M */

/* She stands beside the only lamp: the ground behind her, as seen from it, is darker than without
 * her, and in the three other directions it is as it was. */
TEST_F(Lane, her_shadow_lies_behind_her_as_the_lamp_sees_it) {
    static const Vec2 WAYS[] = { { -0.8f, 0.6f }, { -0.8f, -0.6f } };
    go_to_hour(fixture, 22);
    for (size_t w = 0; w < ARRAY_LEN(WAYS); w++) {
        place_her(fixture, vec2_add(STONE_LANTERN, vec2_scale(WAYS[w], 1.2f)));
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN }, whole));
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .no_her = true }, other));
        Vec2 to = WAYS[w];
        for (int32_t turn = 0; turn < 4; turn++) {
            const Vec2 at = vec2_add(STONE_LANTERN, vec2_scale(to, 2.6f));
            const PixelBox box = box_at(fixture, at, 0.05f, 7);
            if (turn == 0) { /* 0.4 and 0.7 of it */
                CHECK(red_in(whole, box) < 0.85 * red_in(other, box));
            } else {
                CHECK_NEAR(red_in(whole, box), red_in(other, box), 0.5);
            }
            to = (Vec2){ -to.y, to.x };
        }
    }
}

/* on the soil by the pond 38 and 3 of 255 on one card, 18 and 3 on the other; light that stayed the
 * same all the way would be 1.8 and 3.6 times as bright near by, for it comes in ever flatter */
TEST_F(Lane, light_of_a_lamp_falls_off_with_the_distance) {
    static const Vec2 WAY = { -0.8f, -0.6f };
    go_to_hour(fixture, 22);
    REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .no_her = true }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true, .no_her = true }, other));
    double light[2];
    for (int32_t i = 0; i < 2; i++) {
        const Vec2 at = vec2_add(STONE_LANTERN, vec2_scale(WAY, i ? 4.0f : 1.6f));
        const PixelBox box = box_at(fixture, at, 0.05f, 7);
        light[i] = red_in(whole, box) - red_in(other, box);
    }
    CHECK(light[1] > 1);
    CHECK(light[0] > 5 * light[1]);
}

TEST_F(Lane, grass_and_she_take_the_light_of_a_lamp) {
    go_to_hour(fixture, 22);
    place_her(fixture, (Vec2){ 2.2f, 1.4f });
    double light[2];
    for (int32_t bare = 0; bare < 2; bare++) {
        const uint32_t off = bare ? LOOK_GRASS : 0;
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .tricks_off = off }, whole));
        REQUIRE(take(fixture, (Change){ .no_lamps = true, .tricks_off = off }, other));
        const PixelBox box = box_at(fixture, (Vec2){ 3.8f, 1.4f }, 0.1f, 9);
        light[bare] = red_in(whole, box) - red_in(other, box);
    }
    CHECK(light[0] > 1.1 * light[1]); /* more than the soil under it: 24 and 19 */
    const Vec3 breast = vec3_add(fixture->look.her, (Vec3){ 0, 0, 1.1f });
    const PixelBox on_her = box_round(fixture, breast, 8);
    CHECK(red_in(whole, on_her) > red_in(other, on_her) + 15); /* 29 */
}

TEST_F(Lane, light_of_a_door_is_stopped_by_her_and_the_house) {
    static const Vec2 DOOR = { 0.8f, 2.25f }; /* the eastern one */
    go_to_hour(fixture, 22);
    place_her(fixture, (Vec2){ 0.8f, 1.2f });
    REQUIRE(take(fixture, (Change){ .only_lamp = &DOOR }, whole));
    REQUIRE(take(fixture, (Change){ .only_lamp = &DOOR, .no_her = true }, other));
    const PixelBox behind = box_at(fixture, (Vec2){ 0.8f, -0.1f }, 0.05f, 7);
    const PixelBox beside = box_at(fixture, (Vec2){ -0.6f, -0.1f }, 0.05f, 7);
    CHECK(red_in(whole, behind) < 0.75 * red_in(other, behind)); /* 0.5 */
    CHECK_NEAR(red_in(whole, beside), red_in(other, beside), 0.5);
    place_her(fixture, (Vec2){ 0, 9 });
    turn_to_camera(fixture, 1.5f * PI_F, 0.9f, 24);
    static const Vec2 DOORS[] = { { 0.8f, 2.25f }, { -4.0f, 2.25f } };
    for (size_t d = 0; d < ARRAY_LEN(DOORS); d++) {
        REQUIRE(take(fixture, (Change){ .only_lamp = &DOORS[d] }, whole));
        REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
        for (int32_t x = -4; x < 2; x++) {
            const PixelBox box = box_at(fixture, (Vec2){ (float)x, 7.5f }, 0.05f, 10);
            CHECK_NEAR(red_in(whole, box), red_in(other, box), 0.05);
        }
    }
}

TEST_F(Lane, lantern_swings_and_paper_goes_dark_with_its_house) {
    static const Vec2 WINDS[] = { { 0, 0 }, { 14, 6 } };
    const Input still = input_neutral();
    int32_t swung[2];
    for (int32_t w = 0; w < 2; w++) {
        wind_set_mean(&fixture->scene.sim.wind, WINDS[w]);
        for (int32_t i = 0; i < SIM_HZ; i++) { /* the lamps feel it from the next step on */
            scene_step(&fixture->scene, &still);
        }
        REQUIRE(take(fixture, (Change){ 0 }, whole)); /* by day no flame flickers */
        REQUIRE(take(fixture, (Change){ .later_s = 0.5f }, other));
        swung[w] = changed_in(whole, other, (PixelBox){ 0, 0, FB_W, FB_H });
    }
    CHECK_INT(swung[0], 0);
    CHECK(swung[1] > 200); /* 866 and 551 on two cards */
    const PixelBox paper = box_at(fixture, (Vec2){ 1.0f, 2.85f }, 1.5f, 6);
    go_to_hour(fixture, 22);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    go_to_hour(fixture, 3);
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(red_in(other, paper) < 0.6 * red_in(whole, paper)); /* 58 of 157 */
}

/* she between the lamp and the eye: the air behind her does not shine through her */
TEST_F(Lane, halo_stays_behind_what_stands_before_it) {
    go_to_hour(fixture, 22);
    const float yaw = 1.0f, pitch = 0.35f;
    const Vec2 to_eye = { -cosf(yaw), -sinf(yaw) };
    const Vec2 before = vec2_add(STONE_LANTERN, vec2_scale(to_eye, 1.1f));
    place_her(fixture, before);
    turn_to_camera(fixture, yaw, pitch, 9);
    place_her(fixture, before);
    fixture->scene.sim.atmosphere.dew_point_c = fixture->scene.sim.atmosphere.temp_c;
    const uint32_t off = LOOK_AIR;
    REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN }, whole));
    REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .tricks_off = off }, other));
    const Vec3 her = fixture->look.her;
    const PixelBox on_her = box_round(fixture, vec3_add(her, (Vec3){ 0, 0, 0.65f }), 5);
    PixelBox beside = box_round(fixture, vec3_add(her, (Vec3){ 0, 0, 1 }), 5);
    beside.left += 90;
    beside.right += 90;
    const double hers = red_in(whole, on_her) - red_in(other, on_her);
    const double air = red_in(whole, beside) - red_in(other, beside);
    CHECK(air > 20);
    CHECK(hers < 0.22 * air); /* 0.16; 0.29 and more if what hides the lamp has some before it */
}

/* from HER_SHADOW_M on a lamp throws none of hers; it must not stop there at once */
TEST_F(Lane, her_shadow_grows_pale_before_it_ends) {
    go_to_hour(fixture, 22);
    double gone[2];
    for (int32_t i = 0; i < 2; i++) {
        const float far = i ? 4.6f : 3.8f;
        place_her(fixture, vec2_add(STONE_LANTERN, (Vec2){ 0, -far }));
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN }, whole));
        REQUIRE(take(fixture, (Change){ .only_lamp = &STONE_LANTERN, .no_her = true }, other));
        const Vec2 behind = vec2_add(STONE_LANTERN, (Vec2){ 0, -far - 1.3f });
        const PixelBox box = box_at(fixture, behind, 0.05f, 7);
        gone[i] = 1 - red_in(whole, box) / red_in(other, box);
    }
    CHECK(gone[0] > 0.4);                 /* 0.58 */
    CHECK(gone[1] > 0 && gone[1] < 0.16); /* 0.08; 0.25 when it is as dark up to its end */
}

TEST_F(Lane, halo_of_the_lamp_in_the_room_ends_at_the_back_wall) {
    static const Vec2 ROOM = { -1.72f, 3.92f };
    go_to_hour(fixture, 22);
    place_her(fixture, (Vec2){ 0, 9 });
    turn_to_camera(fixture, 1.5f * PI_F, 0.78f, 18);
    fixture->scene.sim.atmosphere.dew_point_c = fixture->scene.sim.atmosphere.temp_c;
    REQUIRE(take(fixture, (Change){ .only_lamp = &ROOM }, whole));
    REQUIRE(take(fixture, (Change){ .only_lamp = &ROOM, .tricks_off = LOOK_AIR }, other));
    int64_t more = 0;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
        more += whole[i] - other[i];
    }
    CHECK(more < 10000); /* 1072; 101284 through the wall */
}

TEST_F(Lane, damp_air_shines_round_a_lantern) {
    go_to_hour(fixture, 22);
    Atmosphere *air = &fixture->scene.sim.atmosphere;
    int64_t more[2] = { 0, 0 };
    for (int32_t damp = 0; damp < 2; damp++) {
        air->dew_point_c = air->temp_c - (damp ? 0.0f : 20.0f);
        REQUIRE(take(fixture, (Change){ .tricks_off = LOOK_AIR }, whole));
        REQUIRE(take(fixture, (Change){ 0 }, other));
        int32_t darker = 0; /* it only adds light */
        for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
            more[damp] += other[i] - whole[i];
            darker += other[i] < whole[i];
        }
        CHECK_INT(darker, 0);
    }
    CHECK(more[1] > FB_W * FB_H / 2);
    CHECK(more[0] < more[1] / 4);
}

TEST_F(Lane, lamps_are_out_long_after_midnight) {
    go_to_hour(fixture, 3);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .no_lamps = true }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

static void go_to_hour(Studio *studio, double hour) {
    scene_start_at(&studio->scene, SOLSTICE_DAY, hour * 3600);
}

static bool meadow_setup(Studio *fixture) {
    return studio_setup(fixture, "meadow");
}

static bool island_setup(Studio *fixture) {
    return studio_setup(fixture, "island");
}

static bool lane_setup(Studio *fixture) {
    return studio_setup(fixture, "lane");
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
    REQUIRE(take(studio, (Change){ 0 }, whole));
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

static int32_t size_of(PixelBox box) {
    return (box.right - box.left) * (box.bottom - box.top);
}

static int32_t changed_in(const uint8_t *a, const uint8_t *b, PixelBox box) {
    int32_t changed = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const size_t at = (size_t)(y * FB_W + x) * 3;
            changed += abs(a[at] - b[at]) > GLOW || abs(a[at + 2] - b[at + 2]) > GLOW;
        }
    }
    return changed;
}

/* round a place in the picture last taken; so many pixels to each side */
static PixelBox box_round(const Studio *studio, Vec3 at, int32_t half_px) {
    const OrbitView *view = &studio->look.camera;
    const Vec3 way = vec3_sub(at, view->eye);
    const float px_per_m = FB_H / 2 / ORBIT_HALF_VIEW / vec3_dot(way, view->fwd);
    const int32_t x = FB_W / 2 + (int32_t)(vec3_dot(way, view->right) * px_per_m);
    const int32_t y = FB_H / 2 - (int32_t)(vec3_dot(way, view->up) * px_per_m);
    CHECK(x >= half_px && y >= half_px && x + half_px <= FB_W && y + half_px <= FB_H);
    return (PixelBox){ x - half_px, y - half_px, x + half_px, y + half_px };
}

/* she goes a little way towards it and stands */
static void turn_to_camera(Studio *studio, float yaw_rad, float pitch_rad, float distance_m) {
    Orbit *orbit = &studio->scene.orbit;
    Input in = input_neutral();
    in.aim = (Vec2){ 0, -1 }; /* down the screen */
    for (int32_t i = 0; i < 90; i++) {
        orbit->yaw_rad = yaw_rad;
        orbit->held_pitch = pitch_rad;
        orbit->distance_m = orbit->prev_distance_m = orbit->wanted_m = distance_m;
        in.move = i < 12 ? in.aim : (Vec2){ 0, 0 };
        scene_step(&studio->scene, &in);
    }
}

/* pale blue and bright, as nothing else on her or round her */
static int32_t shining_in(const uint8_t *px, PixelBox box) {
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const uint8_t *at = px + (size_t)(y * FB_W + x) * 3;
            count += at[2] > 150 && at[2] > at[0] + 30;
        }
    }
    return count;
}

static int32_t lit_in(const uint8_t *px, PixelBox box) {
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const uint8_t *at = px + (size_t)(y * FB_W + x) * 3;
            count += at[0] > UNLIT || at[1] > UNLIT || at[2] > UNLIT;
        }
    }
    return count;
}

/* of red 0, green 1 or blue 2 */
static int32_t sum_in(const uint8_t *px, PixelBox box, int32_t channel) {
    int32_t sum = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            sum += px[(size_t)(y * FB_W + x) * 3 + (size_t)channel];
        }
    }
    return sum;
}

/* how many pixels are clearly bluer in `a` than in `b` */
static int32_t brighter_in(const uint8_t *a, const uint8_t *b, PixelBox box) {
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const size_t at = (size_t)(y * FB_W + x) * 3 + 2;
            count += a[at] > b[at] + 40;
        }
    }
    return count;
}

/* 1 in each pixel that rain has changed */
static void rain_mask(uint8_t *out) {
    for (size_t i = 0; i < (size_t)FB_W * FB_H; i++) {
        out[i] = memcmp(whole + i * 3, other + i * 3, 3) != 0;
    }
}

static float grey_at(const uint8_t *px, int32_t x, int32_t y) {
    const uint8_t *at = px + (size_t)(y * FB_W + x) * 3;
    return 0.299f * at[0] + 0.587f * at[1] + 0.114f * at[2];
}

static float grey_of_block(const uint8_t *px, int32_t left, int32_t top) {
    float sum = 0;
    for (int32_t i = 0; i < BLOCK_PX * BLOCK_PX; i++) {
        sum += grey_at(px, left + i % BLOCK_PX, top + i / BLOCK_PX);
    }
    return sum / (BLOCK_PX * BLOCK_PX);
}

static bool is_inside(PixelBox box, int32_t x, int32_t y) {
    return x >= box.left && x < box.right && y >= box.top && y < box.bottom;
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

static double red_in(const uint8_t *px, PixelBox box) {
    double sum = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            sum += px[(y * FB_W + x) * 3];
        }
    }
    return sum / size_of(box);
}

static PixelBox box_at(const Studio *studio, Vec2 lane, float up_m, int32_t half_px) {
    const Vec3 at = studio->look.set.at;
    return box_round(studio, (Vec3){ at.x + lane.x, at.y + lane.y, at.z + up_m }, half_px);
}

/* the camera stays where it is */
static void place_her(Studio *studio, Vec2 lane) {
    const Vec2 at = LANE_AT_M;
    sim_place_hero(&studio->scene.sim, vec2_add(at, lane));
}
