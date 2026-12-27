/* The glow of the 3D picture lies round what glows, on every card and at the size people play in:
 * a halo is what the glow adds to a picture, and its middle is compared with the place of the
 * light. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hidden_gl.h"
#include "look_scene.h"
#include "look_tricks.h"
#include "scene.h"

#define FB_W 1920
#define FB_H 1080
#define HALO_PX 160   /* so far to each side a halo is looked for */
#define FAR_OFF_PX 3  /* the middle of a halo may lie so far from its light */
#define WIDE_PX 15    /* and so far it reaches at least, on average */
#define FLY_PLACES 24 /* steps of a flight through the picture */
#define JUNE_DAY 164
#define NIGHT_H 23.0
#define HUD_COLS 160
#define HUD_ROWS 45

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame picture;
    bool gl_open;
} Studio;

typedef struct {
    float x, y; /* pixels from the top left */
    float sum;
    float wide_px; /* how far from its middle it lies on average */
} Spot;

/* too large for the stack: without the light and with it, each without its glow and with it */
static uint8_t dark[2][FB_W * FB_H * 3], lit[2][FB_W * FB_H * 3];

static bool studio_setup(Studio *fixture);
static void studio_teardown(Studio *fixture);
static bool take(Studio *studio, uint64_t tricks_off, uint8_t *out_px);
static Spot place_of(const Studio *studio, Vec3 from_origin);
static Spot middle_of(Spot near, float (*light_at)(int32_t x, int32_t y));
static float sign_at(int32_t x, int32_t y);
static float glow_at(int32_t x, int32_t y);

FIXTURE(Studio, studio_setup, studio_teardown)

/* slowly through the picture, so that it stands everywhere in the coarse squares of the glow */
TEST_F(Studio, halo_of_a_firefly_lies_round_it) {
    LookLife *life = &fixture->look.life;
    float worst_px = 0, sum_x = 0, narrowest_px = HALO_PX;
    life->fly_count = 0;
    REQUIRE(take(fixture, LOOK_GLOW, dark[0]) && take(fixture, 0, dark[1]));
    for (int32_t i = 0; i < FLY_PLACES; i++) {
        const Vec3 at = { -4.0f + 0.13f * (float)i, 1.5f - 0.09f * (float)i, 1 };
        life->flies[0] = (Vec4){ at.x, at.y, at.z, 1 };
        life->fly_count = 1;
        REQUIRE(take(fixture, LOOK_GLOW, lit[0]) && take(fixture, 0, lit[1]));
        const Spot place = place_of(fixture, at); /* of the letter's cell: an o lies low in it */
        const Spot fly = middle_of(place, sign_at), halo = middle_of(fly, glow_at);
        CHECK(halo.sum > 1000);
        worst_px = fmaxf(worst_px, hypotf(halo.x - fly.x, halo.y - fly.y));
        sum_x += halo.x - fly.x;
        narrowest_px = fminf(narrowest_px, halo.wide_px);
    }
    printf("    %s: halo %.1f px beside its fly at most, %.1f to the right on average; "
           "%.0f px wide at least\n",
           glr_renderer_short(), (double)worst_px, (double)(sum_x / FLY_PLACES),
           (double)narrowest_px);
    CHECK(narrowest_px > WIDE_PX);
    CHECK(worst_px < FAR_OFF_PX);
}

/* what look_life worked out reaches the grass, and is yellow and green, not blue */
TEST_F(Studio, light_of_a_firefly_falls_on_the_grass) {
    LookLife *life = &fixture->look.life;
    life->flies[0] = (Vec4){ 2, 0, 1, 0.03f }; /* itself next to nothing */
    life->fly_count = 1;
    life->light_first_m = (Vec2){ -16, -16 };
    memset(life->light, 0, sizeof life->light);
    REQUIRE(take(fixture, LOOK_GLOW, dark[0]));
    for (int32_t i = 0; i < LOOK_FLY_LIGHT_COLS * LOOK_FLY_LIGHT_COLS; i++) {
        life->light[i] = 0.5f;
    }
    REQUIRE(take(fixture, LOOK_GLOW, lit[0]));
    double more[3] = { 0, 0, 0 };
    for (size_t i = 0; i < sizeof dark[0]; i++) {
        more[i % 3] += lit[0][i] - dark[0][i];
    }
    CHECK(more[1] / FB_W / FB_H > 1);
    CHECK(more[0] > more[2]);
}

static bool studio_setup(Studio *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    const SceneConfig config = { .def = scene_find("fireflies"),
                                 .sim = { .seed = 7 },
                                 .view = VIEW_WORLD,
                                 .cells_per_metre = 16 };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look) ||
        !atlas_init(&fixture->atlas, FB_W / HUD_COLS, FB_H / HUD_ROWS) ||
        !grid_init(&fixture->hud, HUD_COLS, HUD_ROWS)) {
        return false;
    }
    scene_start_at(&fixture->scene, JUNE_DAY, NIGHT_H * 3600);
    glr_frame_push(&fixture->picture, &fixture->hud, &fixture->atlas, (Vec2){ 0, 0 }, true);
    fixture->picture.look = &fixture->look;
    const LookFrom from = {
        &fixture->scene.sim, &fixture->scene.orbit,    &fixture->scene.eye, NIGHT_DARK, 1,
        (float)FB_W / FB_H,  fixture->scene.def->dress
    };
    look_scene_collect(&fixture->look, &from);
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

static bool take(Studio *studio, uint64_t tricks_off, uint8_t *out_px) {
    studio->look.tricks_off = tricks_off;
    glr_draw(&studio->picture);
    FILE *file = tmpfile();
    if (!file) {
        return false;
    }
    char header[32];
    bool is_read = glr_write_ppm(file);
    rewind(file);
    for (int32_t line = 0; is_read && line < 3; line++) { /* P6, the size, 255 */
        is_read = fgets(header, sizeof header, file) != NULL;
    }
    is_read = is_read && fread(out_px, 1, sizeof dark[0], file) == sizeof dark[0];
    fclose(file);
    return is_read;
}

static Spot place_of(const Studio *studio, Vec3 from_origin) {
    const OrbitView *view = &studio->look.camera;
    const Vec3 way = vec3_sub(vec3_add(from_origin, studio->look.origin), view->eye);
    const float px_per_m = FB_H / 2 / ORBIT_HALF_VIEW / vec3_dot(way, view->fwd);
    return (Spot){ FB_W / 2 + vec3_dot(way, view->right) * px_per_m,
                   FB_H / 2 - vec3_dot(way, view->up) * px_per_m, 0, 0 };
}

static Spot middle_of(Spot near, float (*light_at)(int32_t x, int32_t y)) {
    const int32_t left = (int32_t)lrintf(near.x) - HALO_PX;
    const int32_t top = (int32_t)lrintf(near.y) - HALO_PX;
    CHECK(left >= 0 && top >= 0 && left + 2 * HALO_PX < FB_W && top + 2 * HALO_PX < FB_H);
    Spot sum = { 0 };
    for (int32_t y = top; y <= top + 2 * HALO_PX; y++) {
        for (int32_t x = left; x <= left + 2 * HALO_PX; x++) {
            const float light = light_at(x, y);
            sum.x += light * ((float)x + 0.5f);
            sum.y += light * ((float)y + 0.5f);
            sum.sum += light;
            sum.wide_px += light * hypotf((float)x - near.x, (float)y - near.y);
        }
    }
    const float all = fmaxf(sum.sum, 1);
    return (Spot){ sum.x / all, sum.y / all, sum.sum, sum.wide_px / all };
}

static float sign_at(int32_t x, int32_t y) {
    const size_t at = (size_t)(y * FB_W + x) * 3 + 1;
    const int32_t sign = lit[0][at] - dark[0][at];
    return sign > 1 ? (float)sign : 0;
}

/* what this light alone adds by its glow; 0 on the light itself, which is as bright as can be */
static float glow_at(int32_t x, int32_t y) {
    const size_t at = (size_t)(y * FB_W + x) * 3 + 1;
    const int32_t glow = lit[1][at] - lit[0][at] - (dark[1][at] - dark[0][at]);
    return abs(lit[0][at] - dark[0][at]) > 1 || glow < 2 ? 0 : (float)glow;
}
