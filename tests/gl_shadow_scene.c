/* The shadows of the game itself: scene shadows, collected by view_cast_shadows and drawn by the
 * renderer, in both views. What gl_shadow.c checks with casters of its own, this one checks from
 * the world to the pixel: that nothing that throws a shadow and nothing that can lie in one is
 * forgotten. Each picture is drawn with and without shadows; the quotient of the two is the part of
 * the light that is left. */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hidden_gl.h"
#include "scene_list.h"
#include "view_layers.h"

#define COLS 200 /* 12.5 x 7.5 m from above */
#define ROWS 60
#define CELL_W 6
#define CELL_H 12
#define FB_W (COLS * CELL_W)
#define FB_H (ROWS * CELL_H)
#define FINE_COLS (COLS * FINE_SCALE)
#define FINE_ROWS (ROWS * FINE_SCALE)
#define CELLS_PER_METRE 16
#define SEED 7
#define SOLID 255
#define SOLSTICE_DAY 172
#define MORNING_H 9.0
#define NOON_H 12.0
#define BEHIND_THE_HILL_H 18.35 /* the start lies in the shadow of the hill, all of it */
#define SHADE 0.25f             /* the part of the light that a shadow leaves */
#define IN_SHADOW 0.45f         /* less than this is left: it lies in one */
#define IN_LIGHT 0.95f

typedef enum { ON_HER, ON_GRASS, ON_FIGURE, ON_GROUND_GLYPH, ON_PAPER, IN_AIR, KIND_COUNT } Kind;

typedef struct {
    Atlas atlas[3]; /* world, fine, hero */
    Sim sim;
    ViewOut out;
    GlrFrame picture;
    ViewFrame frame;
    bool gl_open;
} Place;

typedef struct {
    int32_t cells, dark;
} Tally;

/* too large for the stack */
static uint8_t with[FB_W * FB_H * 3], without[FB_W * FB_H * 3];

static const Vec2 START = { 72, 52 };

static bool place_setup(Place *fixture);
static void place_teardown(Place *fixture);
static bool make_solid(Atlas *atlas, int32_t cell_w, int32_t cell_h);
static bool draw(Place *place, ViewKind view, double hour);
static bool read_picture(const char *path, uint8_t *out_px);
static Kind kind_at(const Place *place, CellPos fine);
static void tally(const Place *place, Tally *out);
static float part_at_pixel(int32_t x, int32_t y);
static float part_at(const Place *place, Vec3 at);
static Vec3 shadow_of(const Place *place, Vec3 at);
static Vec3 on_ground(const Place *place, Vec2 at);
static Vec2 shadow_centre_off(const Place *place, Vec3 at);

FIXTURE(Place, place_setup, place_teardown)

/* the hill in the west hides the sun from her, the grass, the posts and stones, and the ground with
 * and without a glyph; at noon the same things lie in the light */
TEST_F(Place, evening_shadow_of_the_hill_lies_on_everything_there_is_in_both_views) {
    static const ViewKind VIEWS[] = { VIEW_TOPDOWN, VIEW_SIDE };
    sim_place_hero(&fixture->sim, (Vec2){ START.x - 4, START.y + 5 }); /* where the grass begins */
    for (int32_t v = 0; v < 2; v++) {
        Tally noon[KIND_COUNT], evening[KIND_COUNT];
        REQUIRE(draw(fixture, VIEWS[v], NOON_H));
        tally(fixture, noon);
        REQUIRE(draw(fixture, VIEWS[v], BEHIND_THE_HILL_H));
        tally(fixture, evening);
        for (int32_t kind = 0; kind < IN_AIR; kind++) {
            const float all = (float)evening[kind].cells;
            CHECK(all > 200);
            CHECK((float)noon[kind].dark < 0.05f * all);
            /* the tip of a post of 5 m and some blades in the north still have the sun */
            CHECK((float)evening[kind].dark > (kind == ON_FIGURE ? 0.65f : 0.9f) * all);
        }
        CHECK_INT(evening[IN_AIR].dark, 0);
    }
}

/* at 9 in the morning, from two places so that the ground is scrolled by a part of a cell */
TEST_F(Place, things_throw_their_shadow_where_the_sun_puts_it) {
    static const Vec2 FEET[] = { { 72, 52 }, { 72.37f, 52.21f } };
    REQUIRE(stones_add(&fixture->sim.stones, &fixture->sim.bodies, (Vec3){ 70, 50.4f, 1 },
                       (Vec3){ 0, 0, 0 }));
    for (int32_t i = 0; i < 2; i++) {
        sim_place_hero(&fixture->sim, FEET[i]);
        REQUIRE(draw(fixture, VIEW_TOPDOWN, MORNING_H));
        const Vec3 head = fixture->sim.gait.body.joint[JOINT_HEAD];
        const Vec3 post = { 74, 53, 1.2f }, stone = { 70, 50.4f, 1 };
        CHECK(part_at(fixture, shadow_of(fixture, head)) < IN_SHADOW);
        CHECK(vec2_len(shadow_centre_off(fixture, shadow_of(fixture, stone))) < 0.02f);
        CHECK(vec2_len(shadow_centre_off(fixture, shadow_of(fixture, post))) < 0.05f);
    }
}

/* the side view at noon: dark earth under her and under the large ball, and not far down or beside
 * them */
TEST_F(Place, cut_earth_is_dark_only_under_things_and_near_the_top) {
    REQUIRE(draw(fixture, VIEW_SIDE, NOON_H));
    static const struct {
        float x_m;
        bool is_under; /* her, or the ball of 0.5 m */
    } PLACES[] = { { 72, true }, { 76, true }, { 74.8f, false } };
    for (int32_t i = 0; i < 3; i++) {
        const Vec3 top = on_ground(fixture, (Vec2){ PLACES[i].x_m, START.y });
        const float just_under = part_at(fixture, vec3_add(top, (Vec3){ 0, 0, -0.06f }));
        CHECK(PLACES[i].is_under ? just_under < IN_SHADOW : just_under > IN_LIGHT);
        CHECK(part_at(fixture, vec3_add(top, (Vec3){ 0, 0, -0.8f })) > IN_LIGHT);
    }
}

static bool place_setup(Place *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    static const int32_t FINER[] = { 1, FINE_SCALE, HERO_SCALE };
    for (int32_t i = 0; i < 3; i++) {
        if (!make_solid(&fixture->atlas[i], CELL_W / FINER[i], CELL_H / FINER[i])) {
            return false;
        }
    }
    if (!sim_init(&fixture->sim, &(SimConfig){ .seed = SEED }) ||
        !view_out_init(&fixture->out, COLS, ROWS)) {
        return false;
    }
    sim_hold_weather(&fixture->sim, REGIME_CLEAR);
    scene_find("shadows")->setup(&fixture->sim);
    const int32_t hero =
        world_add_entity(&fixture->sim.world, on_ground(fixture, START), 0.3f, 1.7f);
    sim_set_hero(&fixture->sim, hero);
    view_out_push_layers(
        &fixture->out, (ViewAtlases){ &fixture->atlas[0], &fixture->atlas[1], &fixture->atlas[2] },
        &fixture->picture);
    fixture->picture.lit = true;
    fixture->picture.grade = (GlrGrade){ .light = { 3, 3, 3 },
                                         .air = { 0.5f, 0.5f, 0.5f },
                                         .matter = { 0.3f, 0.3f, 0.3f },
                                         .colour = 1,
                                         .shade = { SHADE, SHADE, SHADE } };
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->picture);
    return fixture->gl_open;
}

static void place_teardown(Place *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
    for (int32_t i = 0; i < 3; i++) {
        atlas_free(&fixture->atlas[i]);
    }
}

/* every glyph fills its cell; paper and the empty cell have no ink, as in the game */
static bool make_solid(Atlas *atlas, int32_t cell_w, int32_t cell_h) {
    if (!atlas_init(atlas, cell_w, cell_h)) {
        return false;
    }
    const size_t glyph_px = (size_t)cell_w * (size_t)cell_h;
    memset(atlas->bits, SOLID, GLYPH_COUNT * glyph_px);
    memset(atlas->bits, 0, glyph_px); /* the space */
    memset(atlas->bits + (size_t)GLYPH_PAPER * glyph_px, 0, glyph_px);
    return true;
}

static bool draw(Place *place, ViewKind view, double hour) {
    const char *path = test_tmp_path("place.ppm");
    sim_set_calendar(&place->sim, SOLSTICE_DAY, hour * CLOCK_HOUR_S);
    const Vec3 feet = place->sim.world.ents[place->sim.hero_entity].pos;
    const Camera camera = { feet, feet, CELLS_PER_METRE };
    const ViewScene scene = { .sim = &place->sim, .camera = &camera, .alpha = 1, .focus = feet };
    place->frame = view_frame_make(view, &scene, &place->out.world);
    view_draw(view, &scene, &place->out);
    place->picture.count = 0; /* the layers again: they carry the scroll */
    view_out_push_layers(&place->out,
                         (ViewAtlases){ &place->atlas[0], &place->atlas[1], &place->atlas[2] },
                         &place->picture);
    if (!place->out.shadows.on) {
        return false;
    }
    glr_draw(&place->picture);
    if (!glr_read_ppm(path) || !read_picture(path, with)) {
        return false;
    }
    place->out.shadows.on = false;
    glr_draw(&place->picture);
    return glr_read_ppm(path) && read_picture(path, without);
}

static bool read_picture(const char *path, uint8_t *out_px) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    const bool ok = fseek(f, -(long)sizeof with, SEEK_END) == 0 &&
                    fread(out_px, 1, sizeof with, f) == sizeof with;
    fclose(f);
    return ok;
}

/* what the middle of a figure cell of the screen shows */
static Kind kind_at(const Place *place, CellPos fine) {
    const ViewOut *out = &place->out;
    const float col = ((float)fine.col + 0.5f) / FINE_SCALE,
                row = ((float)fine.row + 0.5f) / FINE_SCALE;
    const int32_t hers = (int32_t)((col + out->hero_scroll.x) * HERO_SCALE) +
                         (int32_t)((row + out->hero_scroll.y) * HERO_SCALE) * out->hero.cols;
    if (out->hero.cells[hers].glyph) {
        return ON_HER;
    }
    const Cell figure =
        out->fine.cells[(int32_t)((col + out->scroll.x) * FINE_SCALE) +
                        (int32_t)((row + out->scroll.y) * FINE_SCALE) * out->fine.cols];
    if (figure.glyph) {
        return figure.g > figure.r ? ON_GRASS : ON_FIGURE;
    }
    const int32_t ground =
        (int32_t)(col + out->scroll.x) + (int32_t)(row + out->scroll.y) * out->world.cols;
    if (!(out->world.flags[ground] & CELL_SOLID)) {
        return IN_AIR;
    }
    const uint8_t glyph = out->world.cells[ground].glyph;
    return glyph && glyph != GLYPH_PAPER ? ON_GROUND_GLYPH : ON_PAPER;
}

static void tally(const Place *place, Tally *out) {
    memset(out, 0, KIND_COUNT * sizeof *out);
    for (int32_t row = 0; row < FINE_ROWS; row++) {
        for (int32_t col = 0; col < FINE_COLS; col++) {
            Tally *kind = &out[kind_at(place, (CellPos){ col, row })];
            kind->cells++;
            kind->dark += part_at_pixel(col * (CELL_W / FINE_SCALE) + 1,
                                        row * (CELL_H / FINE_SCALE) + 3) < IN_SHADOW;
        }
    }
}

static float part_at_pixel(int32_t x, int32_t y) {
    const int32_t i = (y * FB_W + x) * 3 + 1;
    return powf((float)with[i] / fmaxf(without[i], 1), 2.2f);
}

/* -1 outside the picture */
static float part_at(const Place *place, Vec3 at) {
    const ScreenPos on = view_project(&place->frame, at);
    const int32_t x = (int32_t)floorf((on.col - place->frame.scroll.x) * CELL_W);
    const int32_t y = (int32_t)floorf((on.row - place->frame.scroll.y) * CELL_H);
    return x < 0 || y < 0 || x >= FB_W || y >= FB_H ? -1 : part_at_pixel(x, y);
}

/* where the shadow of something so high over the ground at (x, y) falls: level ground */
static Vec3 shadow_of(const Place *place, Vec3 at) {
    const Vec3 to_sun = sim_sky(&place->sim)->sun_dir;
    const float way = at.z / to_sun.z;
    return on_ground(place, (Vec2){ at.x - to_sun.x * way, at.y - to_sun.y * way });
}

static Vec3 on_ground(const Place *place, Vec2 at) {
    return (Vec3){ at.x, at.y, terrain_height(&place->sim.terrain, at.x, at.y) };
}

/* how far the middle of what is dark within 0.2 m of a place lies from it */
static Vec2 shadow_centre_off(const Place *place, Vec3 at) {
    float dark = 0;
    Vec2 sum = { 0, 0 };
    for (int32_t ix = -10; ix <= 10; ix++) {
        for (int32_t iy = -10; iy <= 10; iy++) {
            const Vec2 off = { 0.02f * (float)ix, 0.02f * (float)iy };
            const float hidden =
                fmaxf(1 - part_at(place, vec3_add(at, (Vec3){ off.x, off.y, 0 })), 0);
            sum = vec2_add(sum, vec2_scale(off, hidden));
            dark += hidden;
        }
    }
    return dark > 0 ? vec2_scale(sum, 1 / dark) : (Vec2){ 1, 1 };
}
