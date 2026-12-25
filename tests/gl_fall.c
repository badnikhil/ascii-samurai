/* The waterfall on the graphics card: that its shaders work, that its signs fall and its rock lies
 * still, that the bow stands where it must. Not how it looks. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hidden_gl.h"
#include "look_scene.h"
#include "scene.h"

#define FB_W 640
#define FB_H 360
#define STEPS 60
#define DAY 186
#define BOW_H 15.5 /* the sun 42 degrees off the point opposite the middle of the picture */
#define EVENING_H 16.5
#define CELL_W 8
#define CELL_H 16

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame picture;
    bool gl_open;
} FallView;

typedef struct { /* the last ones not included */
    int32_t left, top, right, bottom;
} Box;

static uint8_t one[FB_W * FB_H * 3], other[FB_W * FB_H * 3];

static bool view_setup(FallView *fixture);
static void view_teardown(FallView *fixture);
static bool take(FallView *view, float back, bool has_fall, uint8_t *out_px);
static Box box_at(const FallView *view, Vec2 local, float up_m, int32_t half_px);
static int32_t changed_in(Box box);
static int32_t rows_down(Box box);
static float grey(const uint8_t *px, int32_t x, int32_t y);
static void stand_at(FallView *view, Vec2 local);
static float brightness(const uint8_t *px, Box box);
static float blueness(const uint8_t *px, Box box);
static float darkest_fifth(Box box);
static float redness_at(const FallView *view, float degrees);

FIXTURE(FallView, view_setup, view_teardown)

TEST_F(FallView, same_moment_gives_the_same_waterfall) {
    REQUIRE(take(fixture, 0, true, one));
    REQUIRE(take(fixture, 0.5f, true, other));
    REQUIRE(take(fixture, 0, true, other));
    CHECK_INT(changed_in((Box){ 0, 0, FB_W, FB_H }), 0);
}

TEST_F(FallView, without_its_mesh_the_fall_and_the_rock_are_gone) {
    REQUIRE(take(fixture, 0, true, one));
    REQUIRE(take(fixture, 0, false, other));
    const Box sheet = box_at(fixture, (Vec2){ 1.2f, 0.4f }, 3.5f, 25);
    const Box rock = box_at(fixture, (Vec2){ 1.0f, -5.6f }, 3.0f, 15);
    CHECK(changed_in(sheet) > 1500);
    CHECK(changed_in(rock) > 400);
}

/* Half way down it goes 7 to 9 m/s: some 4 pixels in the 60th part of a second. */
TEST_F(FallView, signs_fall_from_one_picture_to_the_next) {
    const Box sheet = box_at(fixture, (Vec2){ 1.2f, 0.4f }, 3.5f, 34);
    REQUIRE(take(fixture, 0.9f, true, one));
    REQUIRE(take(fixture, 0, true, other));
    const int32_t down = rows_down(sheet);
    CHECK(down >= 2 && down <= 6);
}

TEST_F(FallView, rock_lies_still_while_the_water_goes) {
    const Box rock = box_at(fixture, (Vec2){ 5.0f, -8.0f }, 6.8f, 14);
    const Box wall = box_at(fixture, (Vec2){ 3.0f, 6.4f }, 3.5f, 14);
    const Box sheet = box_at(fixture, (Vec2){ 1.2f, 0.4f }, 3.5f, 14);
    REQUIRE(take(fixture, 0, true, one));
    const Input still = input_neutral();
    for (int32_t i = 0; i < 20; i++) {
        scene_step(&fixture->scene, &still);
    }
    REQUIRE(take(fixture, 0, true, other));
    CHECK(changed_in(rock) < 28 * 28 / 6);
    CHECK(changed_in(wall) < 28 * 28 / 6);
    CHECK(changed_in(sheet) > 28 * 28 / 3);
}

/* From the edge above it: the stream runs over the columns there. Once an unseen plate of the
 * mirror lay over it, and she stood on dry stone. */
TEST_F(FallView, stream_is_seen_from_above_too) {
    stand_at(fixture, (Vec2){ -4.0f, -0.5f });
    REQUIRE(take(fixture, 0, true, one));
    const Box stream = box_at(fixture, (Vec2){ -2.2f, 1.6f }, 7.4f, 12);
    CHECK(blueness(one, stream) > 8); /* the rock under it is grey */
    LookFall *fall = &fixture->look.fall;
    const Vec4 stone = fall->stones[0];
    CHECK(stone.z > 0); /* and it knows what stands in it: foam lies round that */
    const Box foam = box_at(fixture, (Vec2){ stone.x, stone.y }, 7.5f, 34);
    memset(fall->stones, 0, sizeof fall->stones);
    REQUIRE(take(fixture, 0, true, other));
    CHECK(changed_in(foam) > 60);
}

/* each part is left out by what it is drawn from; if it were not drawn, nothing would change */
TEST_F(FallView, ferns_and_the_shadow_of_the_rock_are_there) {
    LookFall *fall = &fixture->look.fall;
    const Box whole = { 0, 0, FB_W, FB_H };
    scene_start_at(&fixture->scene, DAY, EVENING_H * 3600); /* the west wall shades the pool */
    REQUIRE(take(fixture, 0, true, one));
    const int32_t leaves = fall->leaf_count, rock = fall->rock_count;
    fall->leaf_count = 0;
    REQUIRE(take(fixture, 0, true, other));
    CHECK(changed_in(whole) > 400);
    fall->leaf_count = leaves;
    const Box pool = box_at(fixture, (Vec2){ 3.0f, 3.0f }, 0, 8); /* in the shade of the wall */
    const float shaded = brightness(one, pool);
    fall->rock_count = 0;
    REQUIRE(take(fixture, 0, true, other));
    CHECK(brightness(other, pool) > 1.15f * shaded);
    fall->rock_count = rock;
}

TEST_F(FallView, pool_is_green_water_with_white_foam_at_the_foot) {
    REQUIRE(take(fixture, 0, true, one));
    const Box foot = box_at(fixture, (Vec2){ 2.4f, 0.9f }, 0, 14);
    const Box calm = box_at(fixture, (Vec2){ 5.0f, 0.5f }, 0, 14);
    CHECK(blueness(one, calm) > 10);
    CHECK(brightness(one, foot) > 1.6f * brightness(one, calm));
    /* between the signs the water is milky there: 110, and 57 without the surface of the pool */
    const Box churned = box_at(fixture, (Vec2){ 3, -1.5f }, 0, 8);
    CHECK(darkest_fifth(churned) > 80);
    /* and foam lies thick to both sides: 187, and 152 without its signs */
    const Box left = box_at(fixture, (Vec2){ 2, 2 }, 0, 8);
    const Box right = box_at(fixture, (Vec2){ 2, -2 }, 0, 8);
    CHECK(darkest_fifth(left) + darkest_fifth(right) > 2 * 170);
}

/* Her hem hangs as high as shallow water: without foam she stands on it, not in it. */
TEST_F(FallView, water_breaks_round_her) {
    stand_at(fixture, (Vec2){ 5.4f, -0.4f });
    REQUIRE(take(fixture, 0, true, one));
    const Box beside = box_at(fixture, (Vec2){ 5.9f, -0.3f }, 0, 9);
    const Box away = box_at(fixture, (Vec2){ 5.9f, -2.0f }, 0, 9);
    CHECK(brightness(one, beside) > 1.25f * brightness(one, away));
}

/* A drop throws red back at 42.1 degrees from the point opposite the sun and violet at 40.7. */
TEST_F(FallView, bow_stands_at_its_angle_from_the_sun) {
    scene_start_at(&fixture->scene, DAY, BOW_H * 3600);
    REQUIRE(take(fixture, 0, true, one));
    const float red = redness_at(fixture, 42.3f), violet = redness_at(fixture, 40.6f);
    const float inside = redness_at(fixture, 38.5f), outside = redness_at(fixture, 43.6f);
    if (red < violet + 8) {
        printf("    red %.1f violet %.1f inside %.1f outside %.1f\n", (double)red, (double)violet,
               (double)inside, (double)outside);
    }
    CHECK(red > violet + 8);
    CHECK(red > outside + 1); /* by little where the picture is darker, as with the deep black */
}

static bool view_setup(FallView *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    const SceneConfig config = { .def = scene_find("waterfall"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look) ||
        !atlas_init(&fixture->atlas, CELL_W, CELL_H) ||
        !grid_init(&fixture->hud, FB_W / CELL_W, FB_H / CELL_H)) {
        return false;
    }
    scene_start_at(&fixture->scene, DAY, 14.0 * 3600);
    const Input still = input_neutral();
    for (int32_t i = 0; i < STEPS; i++) {
        scene_step(&fixture->scene, &still);
    }
    glr_frame_push(&fixture->picture, &fixture->hud, &fixture->atlas, (Vec2){ 0, 0 }, true);
    fixture->picture.look = &fixture->look;
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->picture);
    return fixture->gl_open && glr_has_look() && take(fixture, 0, true, one);
}

static void view_teardown(FallView *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    grid_free(&fixture->hud);
    atlas_free(&fixture->atlas);
    look_scene_shutdown(&fixture->look);
    scene_shutdown(&fixture->scene);
}

/* back: so much of a step before its end */
static bool take(FallView *view, float back, bool has_fall, uint8_t *out_px) {
    const LookFrom from = { &view->scene.sim,
                            &view->scene.orbit,
                            &view->scene.eye,
                            NIGHT_DARK,
                            1 - back,
                            (float)FB_W / FB_H,
                            NULL };
    look_scene_collect(&view->look, &from);
    const bool is_there = view->look.fall.is_there;
    view->look.fall.is_there = has_fall && is_there;
    glr_draw(&view->picture);
    view->look.fall.is_there = is_there;
    FILE *file = tmpfile();
    char header[32];
    bool is_read = file && glr_write_ppm(file);
    if (is_read) {
        rewind(file);
    }
    for (int32_t line = 0; is_read && line < 3; line++) {
        is_read = fgets(header, sizeof header, file) != NULL;
    }
    const size_t size = (size_t)FB_W * FB_H * 3;
    is_read = is_read && fread(out_px, 1, size, file) == size;
    if (file) {
        fclose(file);
    }
    return is_read;
}

/* round a point of the fall, up_m over the pool */
static Box box_at(const FallView *view, Vec2 local, float up_m, int32_t half_px) {
    const Waterfall *fall = &view->scene.sim.waterfall;
    const Vec2 at = waterfall_world(fall, local);
    const Vec3 o = view->look.origin;
    const float p[4] = { at.x - o.x, at.y - o.y, fall->level_m + up_m - o.z, 1 };
    float clip[4] = { 0 };
    for (int32_t i = 0; i < 16; i++) {
        clip[i % 4] += view->look.to_screen.m[i] * p[i / 4]; /* column by column */
    }
    const int32_t x = (int32_t)((clip[0] / clip[3] * 0.5f + 0.5f) * FB_W);
    const int32_t y = (int32_t)((0.5f - clip[1] / clip[3] * 0.5f) * FB_H);
    const Box box = { x - half_px, y - half_px, x + half_px, y + half_px };
    CHECK(box.left >= 0 && box.top >= 8 && box.right <= FB_W && box.bottom <= FB_H);
    return box;
}

static int32_t changed_in(Box box) {
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            count += fabsf(grey(one, x, y) - grey(other, x, y)) > 12;
        }
    }
    return count;
}

static void stand_at(FallView *view, Vec2 local) {
    sim_place_hero(&view->scene.sim, waterfall_world(&view->scene.sim.waterfall, local));
    const Input still = input_neutral();
    for (int32_t i = 0; i < 2 * STEPS; i++) {
        scene_step(&view->scene, &still);
    }
    CHECK(take(view, 0, true, one)); /* the camera of box_at */
}

/* means of a box, 0..255 */
static float brightness(const uint8_t *px, Box box) {
    float sum = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            sum += grey(px, x, y);
        }
    }
    return sum / (float)((box.right - box.left) * (box.bottom - box.top));
}

/* a fifth of the pixels of the first picture are darker than this: what lies between the signs */
static float darkest_fifth(Box box) {
    const int32_t all = (box.right - box.left) * (box.bottom - box.top);
    for (int32_t level = 0; level < 256; level++) {
        int32_t darker = 0;
        for (int32_t y = box.top; y < box.bottom; y++) {
            for (int32_t x = box.left; x < box.right; x++) {
                darker += grey(one, x, y) < (float)level;
            }
        }
        if (5 * darker >= all) {
            return (float)level;
        }
    }
    return 255;
}

static float blueness(const uint8_t *px, Box box) {
    float sum = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const uint8_t *at = px + (x + y * FB_W) * 3;
            sum += (float)at[2] - (float)at[0];
        }
    }
    return sum / (float)((box.right - box.left) * (box.bottom - box.top));
}

/* how far the first picture has to be moved down to be most like the second one */
static int32_t rows_down(Box box) {
    int32_t best = -8;
    float least = INFINITY;
    for (int32_t down = -8; down <= 8; down++) {
        float sum = 0;
        for (int32_t y = box.top; y < box.bottom; y++) {
            for (int32_t x = box.left; x < box.right; x++) {
                sum += fabsf(grey(one, x, y - down) - grey(other, x, y));
            }
        }
        if (sum < least) {
            least = sum;
            best = down;
        }
    }
    return best;
}

static float grey(const uint8_t *px, int32_t x, int32_t y) {
    if (x < 0 || y < 0 || x >= FB_W || y >= FB_H) {
        return 0;
    }
    const uint8_t *at = px + (x + y * FB_W) * 3;
    return 0.3f * (float)at[0] + 0.6f * (float)at[1] + 0.1f * (float)at[2];
}

/* mean of red less blue, 0..255, of the pixels before the lower half of the fall that lie so many
 * degrees off the point opposite the sun */
static float redness_at(const FallView *view, float degrees) {
    const OrbitView *camera = &view->look.camera;
    const Vec3 sun = view->look.light.to_light;
    const Box box = box_at(view, (Vec2){ 2.0f, 0 }, 2.6f, 80);
    float sum = 0;
    int32_t count = 0;
    for (int32_t y = box.top; y < box.bottom; y++) {
        for (int32_t x = box.left; x < box.right; x++) {
            const float across = (((float)x + 0.5f) / FB_W * 2 - 1) * ORBIT_HALF_VIEW * FB_W / FB_H;
            const float up = (1 - ((float)y + 0.5f) / FB_H * 2) * ORBIT_HALF_VIEW;
            const Vec3 way =
                vec3_norm(vec3_add(camera->fwd, vec3_add(vec3_scale(camera->right, across),
                                                         vec3_scale(camera->up, up))));
            const float angle = acosf(-vec3_dot(way, sun)) * 180 / PI_F;
            if (fabsf(angle - degrees) < 0.35f) {
                const uint8_t *at = one + (x + y * FB_W) * 3;
                sum += (float)at[0] - (float)at[2];
                count++;
            }
        }
    }
    CHECK(count > 100);
    return sum / (float)(count > 0 ? count : 1);
}
