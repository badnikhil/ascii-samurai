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

static bool studio_setup(Studio *fixture);
static void studio_teardown(Studio *fixture);
static bool take(Studio *studio, uint32_t tricks_off, uint8_t *out_px);
static int32_t pixels_apart(const uint8_t *a, const uint8_t *b);

FIXTURE(Studio, studio_setup, studio_teardown)

TEST_F(Studio, same_moment_gives_the_same_picture) {
    REQUIRE(take(fixture, 0, whole));
    REQUIRE(take(fixture, LOOK_HAZE, other)); /* another one in between leaves no trace */
    REQUIRE(take(fixture, 0, other));
    CHECK_INT(pixels_apart(whole, other), 0);
    int32_t lit = 0;
    for (int32_t i = 0; i < FB_W * FB_H * 3; i++) {
        lit += whole[i] > 40;
    }
    CHECK(lit > FB_W * FB_H / 2);
}

TEST_F(Studio, every_trick_can_be_left_out_alone_and_does_something) {
    REQUIRE(take(fixture, 0, whole));
    for (int32_t i = 0; i < LOOK_TRICK_COUNT; i++) {
        REQUIRE(take(fixture, 1u << i, other));
        const int32_t apart = pixels_apart(whole, other);
        if (apart == 0) {
            printf("    without %s nothing changes\n", look_trick_name(i));
        }
        CHECK(apart > 0);
    }
}

/* straight away from the sun the sky once had a line of pixels that were no number, and so
 * black. An NVIDIA card shows the fault; a Radeon does not. */
TEST_F(Studio, sky_opposite_the_sun_has_no_black_pixels) {
    const Vec3 sun = sim_sky(&fixture->scene.sim)->sun_dir;
    Orbit *orbit = &fixture->scene.orbit;
    orbit->pitch_rad = orbit->prev_pitch_rad = 0;
    int32_t black = 0;
    for (int32_t i = 0; i < 16; i++) {
        orbit->yaw_rad = orbit->prev_yaw_rad = atan2f(-sun.y, -sun.x) + 0.011f * (float)(i - 8);
        REQUIRE(take(fixture, LOOK_GRASS, whole));
        for (int32_t px = 0; px < FB_W * FB_H / 4; px++) {
            black += whole[px * 3] + whole[px * 3 + 1] + whole[px * 3 + 2] == 0;
        }
    }
    CHECK_INT(black, 0);
}

static bool studio_setup(Studio *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    const SceneConfig config = {
        .def = scene_find("meadow"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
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
    return fixture->gl_open;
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

static bool take(Studio *studio, uint32_t tricks_off, uint8_t *out_px) {
    const LookFrom from = {
        &studio->scene.sim, &studio->scene.orbit, &studio->scene.eye, NIGHT_DARK, 1,
        (float)FB_W / FB_H
    };
    look_scene_collect(&studio->look, &from);
    studio->look.tricks_off = tricks_off;
    glr_draw(&studio->picture);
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
