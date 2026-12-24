/* The 3D picture on the graphics card: that it is there, that the same moment gives the same
 * picture, and that every trick can be left out on its own. Not how it looks. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hidden_gl.h"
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
    bool no_lamps, no_lamp_shadows;
    float later_s;
} Change;

static void go_to_hour(Studio *studio, double hour);
static bool meadow_setup(Studio *fixture);
static bool lane_setup(Studio *fixture);
static bool studio_setup(Studio *fixture, const char *scene);
static void studio_teardown(Studio *fixture);
static bool take(Studio *studio, Change change, uint8_t *out_px);
static void change_lamps(Studio *studio, const Change *change);
static bool read_picture(uint8_t *out_px);
static int32_t pixels_apart(const uint8_t *a, const uint8_t *b);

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

/* what the lamps see is kept from picture to picture: it must be drawn anew when they swing */
TEST_F(Lane, shadows_of_a_lantern_are_not_those_of_another_moment) {
    go_to_hour(fixture, 22);
    REQUIRE(take(fixture, (Change){ 0 }, whole));
    REQUIRE(take(fixture, (Change){ .later_s = 0.8f }, other));
    CHECK(pixels_apart(whole, other) > 100);
    REQUIRE(take(fixture, (Change){ 0 }, other));
    CHECK_INT(pixels_apart(whole, other), 0);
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
    change_lamps(studio, &change);
    glr_draw(&studio->picture);
    studio->look.set.pond = pond;
    return read_picture(out_px);
}

static void change_lamps(Studio *studio, const Change *change) {
    LookScene *look = &studio->look;
    if (change->later_s > 0) {
        const Sim *sim = &studio->scene.sim;
        const LampMoment moment = { .sky = sim_sky(sim),
                                    .wind = &sim->wind,
                                    .calendar_day = clock_calendar_day(sim_clock(sim)),
                                    .time_s = look->time_s + change->later_s,
                                    .seed = 7,
                                    .dusk = look->light.lamps,
                                    .origin = look->origin,
                                    .her = look->her };
        look_lamps_collect(&look->lamps, &look->set, &moment);
    }
    for (int32_t i = 0; i < LOOK_LIGHTS; i++) {
        LampLight *light = &look->lamps.lights[i];
        light->now *= !change->no_lamps;
        light->shadow *= !change->no_lamp_shadows;
    }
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
