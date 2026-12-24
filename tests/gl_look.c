/* The 3D picture on the graphics card: that it is there, that the same moment gives the same
 * picture, and that every trick can be left out on its own. Not how it looks. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hidden_gl.h"
#include "lane_set.h"
#include "look_scene.h"
#include "look_tricks.h"
#include "scene.h"

#define FB_W 640
#define FB_H 360
#define STEPS 60
#define SOLSTICE_DAY 172
#define MORNING_H 9.0
#define DOWNPOUR_MM_H 20.0f
#define GLOW 8 /* of 255: a light thing brightens all round it by less */
/* Rain changes one pixel in so many at the least. So small a picture has letters of four pixels,
 * and one card draws their strokes three times as wide as another: 1 in 5 or 1 in 16. */
#define RAIN_SHARE 30
#define CELL_W 8
#define CELL_H 16
#define HUD_COLS (FB_W / CELL_W)
#define HUD_ROWS (FB_H / CELL_H)

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame picture;
    bool gl_open;
} Studio;

/* too large for the stack */
static uint8_t whole[FB_W * FB_H * 3], other[FB_W * FB_H * 3];

typedef struct { /* what differs from the scene's own picture */
    uint32_t tricks_off;
    bool no_pond, no_lamps;
    void (*bamboo)(LookScene *); /* does this to it */
    const float *wave_at_m;
    float back; /* so much of a step before its end */
} Change;

typedef struct { /* the last ones not included */
    int32_t left, top, right, bottom;
} PixelBox;

static bool meadow_setup(Studio *fixture);
static bool lane_setup(Studio *fixture);
static bool grove_setup(Studio *fixture);
static bool studio_setup(Studio *fixture, const char *scene);
static void studio_teardown(Studio *fixture);
static bool take(Studio *studio, Change change, uint8_t *out_px);
static bool read_picture(uint8_t *out_px);
static int32_t pixels_apart(const uint8_t *a, const uint8_t *b);
static bool take_rain(Studio *studio, Change change);
static int32_t size_of(PixelBox box);
static int32_t changed_in(const uint8_t *a, const uint8_t *b, PixelBox box);
static PixelBox box_round(const Studio *studio, Vec3 at, int32_t half_px);
static void rain_mask(uint8_t *out);
static double to_the_right(const uint8_t *from, const uint8_t *to, CellPos off);
static double redness_of_change(PixelBox box);

FIXTURE(Studio, meadow_setup, studio_teardown)
typedef Studio Lane;
FIXTURE(Lane, lane_setup, studio_teardown)
typedef Studio Grove;
FIXTURE(Grove, grove_setup, studio_teardown)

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
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    for (int32_t i = 0; i < LOOK_TRICK_COUNT; i++) {
        REQUIRE(take(fixture, (Change){ .tricks_off = 1u << i }, other));
        const int32_t apart = pixels_apart(whole, other);
        if (apart == 0) {
            printf("    without %s nothing changes\n", look_trick_name(i));
        }
        CHECK(apart > 0);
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
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 0);
    REQUIRE(take_rain(fixture, (Change){ .no_lamps = true }));
    const double dark = redness_of_change(all);
    REQUIRE(take_rain(fixture, (Change){ 0 }));
    CHECK(redness_of_change(all) > 1.1 * dark);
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
    REQUIRE(take(fixture, (Change){ .bamboo = without_bamboo }, whole));
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
    REQUIRE(take(fixture, (Change){ .bamboo = without_bamboo }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Grove, bamboo_throws_shadows_and_stands_on_straw) {
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .bamboo = without_shadows }, other));
    CHECK(pixels_apart(whole, other) > FB_W * FB_H / 20);
    REQUIRE(take(fixture, (Change){ .bamboo = without_straw }, other));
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
    REQUIRE(take(fixture, (Change){ .bamboo = without_bamboo }, whole));
    REQUIRE(take(fixture, (Change){ .bamboo = one_before_the_lens }, other));
    CHECK(pixels_apart(whole, other) < 200); /* what lies on the ground under it */
}

TEST_F(Grove, bamboo_has_leaves) {
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .bamboo = without_leaves }, other));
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
        REQUIRE(take(fixture, (Change){ .wave_at_m = at_m, .bamboo = without_bamboo }, bare));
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

static bool meadow_setup(Studio *fixture) {
    return studio_setup(fixture, "meadow");
}

static bool lane_setup(Studio *fixture) {
    return studio_setup(fixture, "lane");
}

static bool grove_setup(Studio *fixture) {
    return studio_setup(fixture, "bamboo");
}

static bool studio_setup(Studio *fixture, const char *scene) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    const SceneConfig config = {
        .def = scene_find(scene), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look) ||
        !atlas_init(&fixture->atlas, CELL_W, CELL_H) ||
        !grid_init(&fixture->hud, HUD_COLS, HUD_ROWS)) {
        return false;
    }
    scene_start_at(&fixture->scene, SOLSTICE_DAY, MORNING_H * 3600);
    const Input still = input_neutral();
    for (int32_t i = 0; i < STEPS; i++) {
        scene_step(&fixture->scene, &still);
    }
    glr_frame_push(&fixture->picture, &fixture->hud, &fixture->atlas, (Vec2){ 0, 0 }, true);
    fixture->picture.look = &fixture->look;
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->picture);
    return fixture->gl_open && glr_has_look(); /* else the shaders do not work */
}

static void studio_teardown(Studio *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    grid_free(&fixture->hud);
    atlas_free(&fixture->atlas);
    look_scene_shutdown(&fixture->look);
    scene_shutdown(&fixture->scene);
}

static bool take(Studio *studio, Change change, uint8_t *out_px) {
    const LookFrom from = { &studio->scene.sim,      &studio->scene.orbit,
                            &studio->scene.eye,      NIGHT_DARK,
                            1 - change.back,         (float)FB_W / FB_H,
                            studio->scene.def->dress };
    look_scene_collect(&studio->look, &from);
    studio->look.tricks_off = change.tricks_off;
    if (change.wave_at_m) {
        studio->look.wave.at_her_m = *change.wave_at_m;
    }
    const Vec4 pond = studio->look.set.pond;
    if (change.no_pond) {
        studio->look.set.pond.z = 0;
    }
    if (change.bamboo) {
        change.bamboo(&studio->look);
    }
    const int32_t lamps = studio->look.set.lamp_count;
    if (change.no_lamps) {
        studio->look.set.lamp_count = 0;
    }
    glr_draw(&studio->picture);
    studio->look.set.lamp_count = lamps;
    studio->look.set.pond = pond;
    return read_picture(out_px);
}

static bool read_picture(uint8_t *out_px) {
    FILE *file = tmpfile();
    if (!file) {
        return false;
    }
    char header[32];
    const size_t size = (size_t)FB_W * FB_H * 3;
    bool is_read = glr_write_ppm(file);
    rewind(file);
    for (int32_t line = 0; is_read && line < 3; line++) { /* P6, the size, 255 */
        is_read = fgets(header, sizeof header, file) != NULL;
    }
    is_read = is_read && fread(out_px, 1, size, file) == size;
    fclose(file);
    return is_read;
}

static int32_t pixels_apart(const uint8_t *a, const uint8_t *b) {
    int32_t apart = 0;
    for (int32_t i = 0; i < FB_W * FB_H; i++) {
        apart += memcmp(a + (size_t)i * 3, b + (size_t)i * 3, 3) != 0;
    }
    return apart;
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
