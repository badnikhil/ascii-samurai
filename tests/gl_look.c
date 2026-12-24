/* The 3D picture on the graphics card: that it is there, that the same moment gives the same
 * picture, and that every trick can be left out on its own. Not how it looks. */
#include "check.h"

#include <math.h>
#include <stdio.h>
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
    bool no_pond;
    const float *wave_at_m;
} Change;

static bool meadow_setup(Studio *fixture);
static bool lane_setup(Studio *fixture);
static bool studio_setup(Studio *fixture, const char *scene);
static void studio_teardown(Studio *fixture);
static bool take(Studio *studio, Change change, uint8_t *out_px);
static bool read_picture(uint8_t *out_px);
static int32_t pixels_apart(const uint8_t *a, const uint8_t *b);
static void one_drop(Rain *rain, Vec3 at, Vec3 aside_mps);
static double slope_of_change(const uint8_t *a, const uint8_t *b);
static double redness_of_change(const uint8_t *a, const uint8_t *b);

FIXTURE(Studio, meadow_setup, studio_teardown)
typedef Studio Lane;
FIXTURE(Lane, lane_setup, studio_teardown)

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

TEST_F(Lane, drops_and_splashes_are_in_the_picture_while_it_rains) {
    Rain *rain = &fixture->scene.sim.rain;
    scene_hold_rain(&fixture->scene, 20);
    const Input still = input_neutral();
    for (int32_t i = 0; i < STEPS; i++) {
        scene_step(&fixture->scene, &still);
    }
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    const uint32_t landed = rain->landed;
    rain->landed = 0;
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK(pixels_apart(whole, other) > 100); /* the splashes */
    rain->count = 0;
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    CHECK(pixels_apart(whole, other) > 1000); /* the drops */
    rain->landed = landed;
}

/* `\\` when it goes to the right, `/` to the left; and none of it is seen through the house */
TEST_F(Lane, drop_lies_along_its_way_and_behind_what_is_before_it) {
    const Vec2 lane = LANE_AT_M;
    const Vec3 in_the_open = { lane.x + 1, lane.y - 1, 1.5f };
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    const Vec3 right = fixture->look.camera.right;
    for (float mps = -4; mps <= 4; mps += 8) {
        one_drop(&fixture->scene.sim.rain, in_the_open, vec3_scale(right, mps));
        REQUIRE(take(fixture, (Change){ 0 }, other));
        CHECK(pixels_apart(whole, other) > 10);
        CHECK(slope_of_change(whole, other) * (double)mps > 0);
    }
    one_drop(&fixture->scene.sim.rain, (Vec3){ lane.x - 2, lane.y + 4.5f, 1 }, (Vec3){ 0 });
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
}

TEST_F(Lane, lamp_near_a_drop_lights_it) {
    scene_start_at(&fixture->scene, SOLSTICE_DAY, 0);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(fixture->look.set.lamp_count > 0);
    const Vec4 from_set = fixture->look.set.lamps[0];
    const Vec3 lamp = vec3_add(fixture->look.set.at, (Vec3){ from_set.x, from_set.y, from_set.z });
    double red[2];
    for (int32_t far = 0; far < 2; far++) {
        const Vec3 at = { lamp.x + 0.6f + (float)far * 5, lamp.y - 0.6f - (float)far * 3, lamp.z };
        one_drop(&fixture->scene.sim.rain, at, (Vec3){ 0 });
        REQUIRE(take(fixture, (Change){ 0 }, other));
        red[far] = redness_of_change(whole, other);
    }
    CHECK(red[0] > 1.3 * red[1]);
}

/* 0.6 s after they fell: the crown on the ground is over, the ring on the pond still runs, and
 * after 1.2 s there is neither */
TEST_F(Lane, ring_runs_on_the_pond_when_a_splash_on_the_ground_is_over) {
    Rain *rain = &fixture->scene.sim.rain;
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    const Vec3 set = fixture->look.set.at;
    const Vec4 pond = fixture->look.set.pond;
    const Vec2 places[2] = { { set.x + pond.x, set.y + pond.y }, { set.x + 1, set.y - 1 } };
    const uint32_t ages[] = { 6, 36, 72 };
    const bool shows[2][3] = { { true, true, false }, { true, false, false } };
    for (int32_t place = 0; place < 2; place++) {
        for (int32_t age = 0; age < 3; age++) {
            rain->step = 1000;
            rain->landed = 1;
            rain->landings[0] = (RainLanding){ .at = { places[place].x, places[place].y, 0 },
                                               .diameter_mm = 4,
                                               .step = 1000 - ages[age],
                                               .has_crown = 1 };
            REQUIRE(take(fixture, (Change){ 0 }, other));
            CHECK_INT(pixels_apart(whole, other) > 0, shows[place][age]);
        }
    }
}

/* the box of the drops is 20 m wide, the ground in the picture nearly 30 */
TEST_F(Studio, rain_reaches_every_corner_from_far_away) {
    fixture->scene.orbit.distance_m = fixture->scene.orbit.wanted_m = 40;
    fixture->scene.orbit.prev_distance_m = 40;
    scene_hold_rain(&fixture->scene, 20);
    const Input still = input_neutral();
    scene_step(&fixture->scene, &still);
    fixture->scene.sim.rain.landed = 0;
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    fixture->scene.sim.rain.count = 0;
    REQUIRE(take(fixture, (Change){ 0 }, other));
    const int32_t all = pixels_apart(whole, other);
    for (int32_t corner = 0; corner < 4; corner++) {
        const int32_t left = corner % 2 * (FB_W - FB_W / 8), top = corner / 2 * (FB_H - FB_H / 8);
        int32_t apart = 0;
        for (int32_t y = top; y < top + FB_H / 8; y++) {
            const size_t at = ((size_t)y * FB_W + (size_t)left) * 3;
            for (size_t x = 0; x < FB_W / 8 * 3; x += 3) {
                apart += memcmp(whole + at + x, other + at + x, 3) != 0;
            }
        }
        CHECK(apart > all / 64 / 4); /* a quarter of what is there on average */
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

static bool meadow_setup(Studio *fixture) {
    return studio_setup(fixture, "meadow");
}

static bool lane_setup(Studio *fixture) {
    return studio_setup(fixture, "lane");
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
    const LookFrom from = {
        &studio->scene.sim, &studio->scene.orbit,    &studio->scene.eye, NIGHT_DARK, 1,
        (float)FB_W / FB_H, studio->scene.def->dress
    };
    look_scene_collect(&studio->look, &from);
    studio->look.tricks_off = change.tricks_off;
    if (change.wave_at_m) {
        studio->look.wave.at_her_m = *change.wave_at_m;
    }
    const Vec4 pond = studio->look.set.pond;
    if (change.no_pond) {
        studio->look.set.pond.z = 0;
    }
    glr_draw(&studio->picture);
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

static void one_drop(Rain *rain, Vec3 at, Vec3 aside_mps) {
    rain->landed = 0;
    rain->count = 1;
    rain->x_m[0] = at.x;
    rain->y_m[0] = at.y;
    rain->z_m[0] = at.z;
    rain->east_mps[0] = aside_mps.x;
    rain->north_mps[0] = aside_mps.y;
    rain->fall_mps[0] = 8;
    rain->diameter_mm[0] = 3;
}

/* over 0 when the pixels that differ lie from the upper left to the lower right */
static double slope_of_change(const uint8_t *a, const uint8_t *b) {
    double n = 0, x = 0, y = 0, xy = 0;
    for (int32_t i = 0; i < FB_W * FB_H; i++) {
        if (memcmp(a + (size_t)i * 3, b + (size_t)i * 3, 3) != 0) {
            n++;
            x += i % FB_W;
            y += i / FB_W;
            xy += (double)(i % FB_W) * (i / FB_W);
        }
    }
    return n > 0 ? xy / n - x / n * y / n : 0;
}

/* red over blue of what is brighter in b */
static double redness_of_change(const uint8_t *a, const uint8_t *b) {
    double red = 0, blue = 1;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i += 3) {
        red += b[i] > a[i] ? b[i] - a[i] : 0;
        blue += b[i + 2] > a[i + 2] ? b[i + 2] - a[i + 2] : 0;
    }
    return red / blue;
}
