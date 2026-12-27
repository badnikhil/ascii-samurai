/* The trees on the graphics card: that they are drawn, that nothing shows through a crown, and that
 * they throw shadows. Not how they look. */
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
#define NOON_DAY 172
#define NOON_H 14.0
#define CELL_W 8
#define CELL_H 16

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame picture;
    bool gl_open;
} Studio;

/* too large for the stack */
static uint8_t whole[FB_W * FB_H * 3], other[FB_W * FB_H * 3], bare[FB_W * FB_H * 3];

typedef enum { WITH_ALL, WITHOUT_TREES, WITHOUT_SIGNS, ONLY_SHADOWS } Drawn;

static bool studio_setup(Studio *fixture);
static void studio_teardown(Studio *fixture);
static bool take(Studio *studio, uint64_t tricks_off, Drawn drawn, uint8_t *out_px);
static bool read_picture(uint8_t *out_px);
static Vec2 pixel_of(const LookScene *look, Vec4 at);
static bool differ(int32_t x, int32_t y);
static int32_t brightest(const int32_t *by_value, int32_t count);

FIXTURE(Studio, studio_setup, studio_teardown)

/* The grass behind it is drawn or left out: within the clouds of a crown that must change nothing.
 * Their rims are ragged, so only the inner part of each is looked at. */
TEST_F(Studio, nothing_shows_through_a_crown) {
    const uint32_t still = LOOK_GLOW | LOOK_SEEDS;
    REQUIRE(take(fixture, still, WITHOUT_SIGNS, whole));
    REQUIRE(take(fixture, still | LOOK_GRASS, WITHOUT_SIGNS, other));
    int32_t looked = 0, through = 0, grass = 0;
    for (int32_t i = 0; i < FB_W * FB_H; i++) {
        grass += differ(i % FB_W, i / FB_W);
    }
    CHECK(grass > FB_W * FB_H / 10);
    const LookScene *look = &fixture->look;
    REQUIRE(take(fixture, still, WITH_ALL, whole)); /* collects the clouds again */
    REQUIRE(take(fixture, still | LOOK_GRASS, WITH_ALL, other));
    for (int32_t i = 0; i < look->trees.clouds.count; i++) {
        const Vec4 cloud = look->trees.clouds.items[i].at;
        const Vec2 middle = pixel_of(look, cloud);
        const float px_per_m = FB_H / (2 * ORBIT_HALF_VIEW * 24);
        const int32_t half = (int32_t)(0.25f * cloud.w * px_per_m);
        for (int32_t y = (int32_t)middle.y - half; y <= (int32_t)middle.y + half; y++) {
            for (int32_t x = (int32_t)middle.x - half; x <= (int32_t)middle.x + half; x++) {
                if (x >= 0 && y >= 0 && x < FB_W && y < FB_H) {
                    looked++;
                    through += differ(x, y);
                }
            }
        }
    }
    CHECK(looked > 1000);
    CHECK_INT(through, 0);
}

TEST_F(Studio, signs_are_brighter_than_the_body_they_stand_on) {
    REQUIRE(take(fixture, LOOK_GRASS | LOOK_GLOW, WITH_ALL, whole));
    REQUIRE(take(fixture, LOOK_GRASS | LOOK_GLOW, WITHOUT_SIGNS, other));
    REQUIRE(take(fixture, LOOK_GRASS | LOOK_GLOW, ONLY_SHADOWS, bare));
    int32_t with[256] = { 0 }, without[256] = { 0 }, apart = 0;
    for (int32_t i = 1; i < FB_W * FB_H * 3; i += 3) { /* green */
        /* where its body is: the signs of a rim lie over the ground beside it */
        if (whole[i] != other[i] && other[i] != bare[i]) {
            apart++;
            with[whole[i]]++;
            without[other[i]]++;
        }
    }
    CHECK(apart > FB_W * FB_H / 30);
    CHECK(brightest(with, apart / 20) > brightest(without, apart / 20) + 10);
}

TEST_F(Studio, crown_shades_the_grass) {
    REQUIRE(take(fixture, LOOK_GLOW, WITHOUT_TREES, whole));
    REQUIRE(take(fixture, LOOK_GLOW, ONLY_SHADOWS, other));
    int32_t darker = 0, brighter = 0;
    for (int32_t i = 1; i < FB_W * FB_H * 3; i += 3) {
        darker += whole[i] > other[i] + 10;
        brighter += whole[i] + 10 < other[i];
    }
    CHECK(darker > FB_W * FB_H / 100);
    CHECK(brighter < darker / 50);
}

static bool studio_setup(Studio *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    const SceneConfig config = {
        .def = scene_find("trees"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look) ||
        !atlas_init(&fixture->atlas, CELL_W, CELL_H) ||
        !grid_init(&fixture->hud, FB_W / CELL_W, FB_H / CELL_H)) {
        return false;
    }
    scene_start_at(&fixture->scene, NOON_DAY, NOON_H * 3600);
    const Input still = input_neutral();
    for (int32_t i = 0; i < 10; i++) {
        scene_step(&fixture->scene, &still);
    }
    glr_frame_push(&fixture->picture, &fixture->hud, &fixture->atlas, (Vec2){ 0, 0 }, true);
    fixture->picture.look = &fixture->look;
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->picture);
    return fixture->gl_open && glr_has_look();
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

static bool take(Studio *studio, uint64_t tricks_off, Drawn drawn, uint8_t *out_px) {
    const LookFrom from = {
        &studio->scene.sim, &studio->scene.orbit,    &studio->scene.eye, NIGHT_DARK, 1,
        (float)FB_W / FB_H, studio->scene.def->dress
    };
    look_scene_collect(&studio->look, &from);
    studio->look.tricks_off = tricks_off;
    LookTrees *trees = &studio->look.trees;
    if (drawn != WITH_ALL) {
        memset(trees->by_pattern, 0, sizeof trees->by_pattern);
        for (int32_t range = 0; range < SIGN_RANGES; range++) {
            trees->signed_wood[range].count = 0;
        }
    }
    if (drawn == WITHOUT_TREES || drawn == ONLY_SHADOWS) {
        trees->clouds.count = trees->far_clouds.count = trees->wood.count = 0;
    }
    if (drawn == WITHOUT_TREES) {
        for (int32_t map = 0; map < TREE_SHADOW_MAPS; map++) {
            trees->cast_clouds[map].count = trees->cast_wood[map].count = 0;
        }
    }
    glr_draw(&studio->picture);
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

static Vec2 pixel_of(const LookScene *look, Vec4 at) {
    const float *m = look->to_screen.m; /* columns */
    const float x = m[0] * at.x + m[4] * at.y + m[8] * at.z + m[12];
    const float y = m[1] * at.x + m[5] * at.y + m[9] * at.z + m[13];
    const float w = m[3] * at.x + m[7] * at.y + m[11] * at.z + m[15];
    return (Vec2){ (x / w * 0.5f + 0.5f) * FB_W, (0.5f - y / w * 0.5f) * FB_H };
}

static bool differ(int32_t x, int32_t y) {
    const size_t at = (size_t)(x + y * FB_W) * 3;
    return memcmp(whole + at, other + at, 3) != 0;
}

/* the value that `count` of them reach or pass */
static int32_t brightest(const int32_t *by_value, int32_t count) {
    int32_t value = 255;
    while (value > 0 && (count -= by_value[value]) > 0) {
        value--;
    }
    return value;
}
