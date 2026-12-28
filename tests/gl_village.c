/* The village on the graphics card: that it is in the picture, that light comes through its paper
 * by night and not by day, and that smoke rises by day. Not how it looks. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "hidden_gl.h"
#include "look_scene.h"
#include "scene.h"

#define FB_W 640
#define FB_H 360
#define CELL_W 8
#define CELL_H 16
#define STEPS 60
#define SOLSTICE_DAY 172
#define NOON_H 11
#define NIGHT_H 23
#define BEFORE_M 4.0f /* from the front of a house to her */
#define BEHIND_M 4.0f /* from its back: there the smoke rises in the picture */

typedef struct {
    Scene scene;
    LookScene look;
    Atlas atlas;
    Grid hud;
    GlrFrame picture;
    bool gl_open;
} Studio;

typedef struct {
    int32_t warm; /* pixels of the colour of a lamp behind paper */
    int64_t sum;  /* of all colours */
} Light;

static uint8_t pixels[FB_W * FB_H * 3]; /* too large for the stack */

static bool studio_setup(Studio *fixture);
static void studio_teardown(Studio *fixture);
static void stand_at(Studio *studio, const House *house, float y_m, float hour);
static bool take(Studio *studio, Light *out);

FIXTURE(Studio, studio_setup, studio_teardown)

/* against the same house with dark paper: its lamps light the wood in both */
TEST_F(Studio, light_comes_through_the_paper_by_night_only) {
    const House *house = &fixture->scene.sim.village.houses[0]; /* a large one always has paper */
    static const float HOURS[2] = { NOON_H, NIGHT_H };
    VillageLook *village = &fixture->look.village;
    int32_t glowing[2];
    for (int32_t i = 0; i < 2; i++) {
        stand_at(fixture, house, -house->walls.half_m.y - BEFORE_M, HOURS[i]);
        Light with, without;
        REQUIRE(take(fixture, &with));
        static VillageFace lit[VILLAGE_FACES_MAX];
        memcpy(lit, village->faces, (size_t)village->face_count * sizeof *lit);
        for (int32_t f = 0; f < village->face_count; f++) {
            village->faces[f].glow = 0;
        }
        village->changes++; /* the card loads them again */
        REQUIRE(take(fixture, &without));
        memcpy(village->faces, lit, (size_t)village->face_count * sizeof *lit);
        village->changes++;
        glowing[i] = with.warm - without.warm;
    }
    CHECK(glowing[1] > 500); /* 1998 by night, 63 by day */
    CHECK(glowing[0] * 10 < glowing[1]);
}

/* under the eaves and beside the walls it is dark: more of it than her own shadow alone */
TEST_F(Studio, paper_goes_dark_with_its_lamp) {
    const House *house = &fixture->scene.sim.village.houses[0];
    stand_at(fixture, house, -house->walls.half_m.y - BEFORE_M, NIGHT_H);
    Light lit, out;
    REQUIRE(take(fixture, &lit));
    const VillageLook *village = &fixture->look.village;
    for (int32_t i = 0; i < village->lamp_count; i++) {
        const Vec2 at = { village->at.x + village->lamps[i].x, village->at.y + village->lamps[i].y };
        CHECK(lamp_orders_put_out(&fixture->scene.sim.lamp_orders, at, 0));
    }
    stand_at(fixture, house, -house->walls.half_m.y - BEFORE_M, NIGHT_H);
    REQUIRE(take(fixture, &out));
    CHECK(lit.warm > 500);
    CHECK(out.warm * 10 < lit.warm);
}

TEST_F(Studio, houses_throw_shadows) {
    const House *house = &fixture->scene.sim.village.houses[0];
    stand_at(fixture, house, -house->walls.half_m.y - BEFORE_M, NOON_H);
    const int32_t faces = fixture->look.village.face_count;
    int64_t darker[2];
    for (int32_t i = 0; i < 2; i++) {
        Light with, without;
        fixture->look.village.face_count = i ? faces : 0;
        fixture->look.tricks_off = 0;
        REQUIRE(take(fixture, &with));
        fixture->look.tricks_off = LOOK_SHADOW;
        REQUIRE(take(fixture, &without));
        darker[i] = without.sum - with.sum;
    }
    fixture->look.tricks_off = 0;
    CHECK(darker[1] > 3 * darker[0]);
}

/* the solid posts are for the flat views */
TEST_F(Studio, plain_posts_are_not_drawn_over_the_houses) {
    Village *village = &fixture->scene.sim.village;
    const House *house = &village->houses[0];
    const ColliderId end = village->end_collider;
    stand_at(fixture, house, -house->walls.half_m.y - BEFORE_M, NOON_H);
    const int32_t vertices = fixture->look.things.vertex_count;
    village->end_collider = village->first_collider;
    stand_at(fixture, house, -house->walls.half_m.y - BEFORE_M, NOON_H);
    village->end_collider = end;
    CHECK(fixture->look.things.vertex_count > vertices + 1000);
}

TEST_F(Studio, smoke_is_over_the_roofs_by_day) {
    const Village *village = &fixture->scene.sim.village;
    int32_t with_fire = 0;
    while (!village->houses[with_fire].has_smoke) {
        with_fire++;
    }
    const House *house = &village->houses[with_fire];
    stand_at(fixture, house, house->walls.half_m.y + BEHIND_M, NOON_H);
    Light with, without;
    REQUIRE(take(fixture, &with));
    fixture->look.village.smoke_count = 0;
    REQUIRE(take(fixture, &without));
    CHECK(with.sum * 100 > without.sum * 102); /* 4.5 % brighter */
}

static bool studio_setup(Studio *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    const SceneConfig config = {
        .def = scene_find("island"), .sim = { .seed = 7 }, .view = VIEW_WORLD, .cells_per_metre = 16
    };
    if (!scene_init(&fixture->scene, &config) || !look_scene_init(&fixture->look) ||
        !atlas_init(&fixture->atlas, CELL_W, CELL_H) ||
        !grid_init(&fixture->hud, FB_W / CELL_W, FB_H / CELL_H)) {
        return false;
    }
    sim_hold_weather(&fixture->scene.sim, REGIME_CLEAR);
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

static void stand_at(Studio *studio, const House *house, float y_m, float hour) {
    Scene *scene = &studio->scene;
    sim_place_hero(&scene->sim, plot_to_world(&house->walls, (Vec2){ 0, y_m }));
    scene_start_at(scene, SOLSTICE_DAY, hour * 3600);
    const Input still = input_neutral();
    for (int32_t i = 0; i < STEPS; i++) {
        scene_step(scene, &still);
    }
    scene->eye = eye_used_to(sim_sky(&scene->sim));
    orbit_come_to(&scene->orbit, scene->sim.world.ents[scene->marker].pos);
    const LookFrom from = { &scene->sim, &scene->orbit,      &scene->eye, NIGHT_DARK,
                            1,           (float)FB_W / FB_H, NULL };
    look_scene_collect(&studio->look, &from);
}

/* of what was collected last */
static bool take(Studio *studio, Light *out) {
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
    is_read = is_read && fread(pixels, 1, sizeof pixels, file) == sizeof pixels;
    fclose(file);
    *out = (Light){ 0 };
    for (int32_t i = 0; i < FB_W * FB_H; i++) {
        const int32_t red = pixels[i * 3], green = pixels[i * 3 + 1], blue = pixels[i * 3 + 2];
        out->warm += red > 100 && red * 2 > blue * 3;
        out->sum += red + green + blue;
    }
    return is_read;
}
