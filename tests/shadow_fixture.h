/* shadow_fixture: what the tests of shadow share: gl_shadow.c, gl_shadow_side.c,
 * gl_shadow_scroll.c. */
#ifndef SHADOW_FIXTURE_H
#define SHADOW_FIXTURE_H
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "glr.h"
#include "hidden_gl.h"
#include "noise.h"
#include "view_layers.h"

#define COLS 160 /* the world grid; its cells are 6x12 px */
#define ROWS 80
#define CELL_W 6
#define CELL_H 12
#define FB_W (COLS * CELL_W)
#define FB_H (ROWS * CELL_H)
#define FINE_W (CELL_W / FINE_SCALE)
#define FINE_H (CELL_H / FINE_SCALE)
#define LAND_POSTS 64
#define SOLID 255
#define DEG (3.14159265f / 180)

typedef struct {
    Atlas world, fine, hero;
    ViewOut out;
    GlrFrame frame;
    GlrGrade grade;
    Shadows *shadows;
    const char *path;
    bool gl_open;
} Field;

/* too large for the stack */
static float land_m[LAND_POSTS * LAND_POSTS];

static uint8_t pixels[FB_W * FB_H * 3];

static const Rgb WHITE = { 255, 255, 255 };

static inline bool field_setup(Field *fixture);
static inline void field_teardown(Field *fixture);
static inline bool make_solid(Atlas *atlas, int32_t cell_w, int32_t cell_h);
static inline void look_down(Field *field, Vec2 west_north, float cell_m);
static inline void look_north(Field *field, Vec3 west_top, float cell_m);
static inline void light_from(Field *field, float altitude_deg, float azimuth_deg);
static inline void add_post(Field *field, Vec2 at, float radius_m, float height_m);
static inline void roughen_land(Field *field);
static inline bool draw(Field *field);
static inline Rgb pixel_at(const Field *field, Vec3 at);
static inline Rgb cell_pixel(CellPos cell);
static inline float lit_at(const Field *field, Vec3 at);
static inline float lit_of(Rgb pixel);

static inline bool field_setup(Field *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    if (!make_solid(&fixture->world, CELL_W, CELL_H) ||
        !make_solid(&fixture->fine, FINE_W, FINE_H) ||
        !make_solid(&fixture->hero, CELL_W / HERO_SCALE, CELL_H / HERO_SCALE) ||
        !view_out_init(&fixture->out, COLS - 1, ROWS - 1)) {
        return false;
    }
    Grid *world = &fixture->out.world;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        world->cells[i] = cell_of('#', WHITE);
        world->depth_m[i] = 0;
    }
    memset(land_m, 0, sizeof land_m);
    fixture->shadows = &fixture->out.shadows;
    fixture->shadows->posts_m = land_m;
    fixture->shadows->posts_x = fixture->shadows->posts_y = LAND_POSTS;
    fixture->grade = (GlrGrade){ .light = { 1, 1, 1 }, .colour = 1 };
    fixture->path = test_tmp_path("shadow.ppm");
    view_out_push_layers(&fixture->out,
                         (ViewAtlases){ &fixture->world, &fixture->fine, &fixture->hero },
                         &fixture->frame);
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->frame);
    return fixture->gl_open;
}

static inline void field_teardown(Field *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    view_out_free(&fixture->out);
    atlas_free(&fixture->world);
    atlas_free(&fixture->fine);
    atlas_free(&fixture->hero);
}

static inline bool make_solid(Atlas *atlas, int32_t cell_w, int32_t cell_h) {
    if (!atlas_init(atlas, cell_w, cell_h)) {
        return false;
    }
    const size_t glyph_px = (size_t)cell_w * (size_t)cell_h;
    memset(atlas->bits + (size_t)('#' - GLYPH_FIRST) * glyph_px, SOLID, glyph_px);
    return true;
}

/* straight down on level ground, every figure cell a square of cell_m */
static inline void look_down(Field *field, Vec2 west_north, float cell_m) {
    Shadows *s = field->shadows;
    s->corner = (Vec3){ west_north.x, west_north.y, 0 };
    s->per_col = (Vec3){ cell_m, 0, 0 };
    s->per_row = (Vec3){ 0, -cell_m, 0 };
    s->per_depth = (Vec3){ 0, 0, -1 };
    s->cell_m = cell_m;
    s->is_cut = false;
}

/* the side view on the upright plane through the corner, where the ground is cut */
static inline void look_north(Field *field, Vec3 west_top, float cell_m) {
    Shadows *s = field->shadows;
    s->corner = west_top;
    s->per_col = (Vec3){ cell_m, 0, 0 };
    s->per_row = (Vec3){ 0, 0, -cell_m };
    s->per_depth = (Vec3){ 0, 1, 0 };
    s->cell_m = cell_m;
    s->focus = west_top;
    s->is_cut = true;
}

/* azimuth from north to east; nothing is in its way yet */
static inline void light_from(Field *field, float altitude_deg, float azimuth_deg) {
    const float level = cosf(altitude_deg * DEG);
    field->shadows->to_light = (Vec3){ level * sinf(azimuth_deg * DEG),
                                       level * cosf(azimuth_deg * DEG), sinf(altitude_deg * DEG) };
    field->shadows->on = true;
    field->shadows->count = field->shadows->hero_count = 0;
}

static inline void add_post(Field *field, Vec2 at, float radius_m, float height_m) {
    const Shape post = shape_post((Vec3){ at.x, at.y, 0 }, radius_m, height_m);
    shadow_add_shape(field->shadows, &post);
}

/* waves of 0.5 m, the way worn hills are rough */
static inline void roughen_land(Field *field) {
    for (int32_t y = 0; y < LAND_POSTS; y++) {
        for (int32_t x = 0; x < LAND_POSTS; x++) {
            land_m[y * LAND_POSTS + x] = 2 * noise2((float)x * 0.23f, (float)y * 0.23f, 1);
        }
    }
    field->shadows->posts_hash++;
    field->shadows->highest_m = 2;
}

static inline bool draw(Field *field) {
    field->frame.lit = true;
    field->frame.grade = field->grade;
    glr_draw(&field->frame);
    if (!glr_read_ppm(field->path)) {
        return false;
    }
    FILE *f = fopen(field->path, "rb");
    if (!f) {
        return false;
    }
    const bool ok = fseek(f, -(long)sizeof pixels, SEEK_END) == 0 &&
                    fread(pixels, 1, sizeof pixels, f) == sizeof pixels;
    fclose(f);
    return ok;
}

/* the middle of the figure cell that shows the place; black outside the picture */
static inline Rgb pixel_at(const Field *field, Vec3 at) {
    const Shadows *s = field->shadows;
    const Vec3 from = vec3_sub(at, s->corner);
    const int32_t col = (int32_t)(vec3_dot(from, s->per_col) / vec3_dot(s->per_col, s->per_col));
    const int32_t row = (int32_t)(vec3_dot(from, s->per_row) / vec3_dot(s->per_row, s->per_row));
    if (col < 0 || row < 0 || col >= FB_W / FINE_W || row >= FB_H / FINE_H) {
        return (Rgb){ 0, 0, 0 };
    }
    return cell_pixel((CellPos){ col, row });
}

/* the middle of a cell of the figure grid */
static inline Rgb cell_pixel(CellPos cell) {
    const uint8_t *p =
        &pixels[((cell.row * FINE_H + FINE_H / 2) * FB_W + cell.col * FINE_W + FINE_W / 2) * 3];
    return (Rgb){ p[0], p[1], p[2] };
}

static inline float lit_at(const Field *field, Vec3 at) {
    return lit_of(pixel_at(field, at));
}

/* undoes the display curve and the roll-off x (1 + x / 64) / (1 + x) of white in light x = 1 */
static inline float lit_of(Rgb pixel) {
    return powf((float)pixel.g / 255, 2.2f) / (65.0f / 128);
}
#endif
