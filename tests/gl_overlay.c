/* the overlay layer as the glyph pass draws it, one probe pixel per cell: plates, text on
 * plates, and the dimming of the world under the layer */
#include "check.h"

#include <stdio.h>

#include "glr.h"
#include "hidden_gl.h"

#define COLS 4
#define CELL_W 6
#define CELL_H 12
#define FB_W (COLS * CELL_W)
#define FB_H CELL_H
#define COLOUR_TOLERANCE 1 /* the framebuffer rounds to 8 bits */

enum { EMPTY_COL, PLATE_COL, BLANK_TEXT_COL, SOLID_TEXT_COL }; /* what the overlay has where */

typedef struct {
    Atlas atlas; /* '#' is solid, every other glyph has no ink */
    Grid world, overlay;
    GlrFrame frame;
    bool gl_open;
} Overlay;

static const Rgb WORLD = { 200, 100, 0 };
static const Rgb TEXT = { 10, 20, 30 };

static bool overlay_setup(Overlay *fixture);
static void overlay_teardown(Overlay *fixture);
static void draw_and_probe(const Overlay *fixture, Rgb out_colour[COLS]);
static void check_colour(Rgb actual, Rgb expected);

FIXTURE(Overlay, overlay_setup, overlay_teardown)

/* a plate keeps 30 % of the world and adds (6, 8, 12): 200 -> 66, 100 -> 38, 0 -> 12 */
TEST_F(Overlay, text_sits_on_the_same_plate_as_the_cell_beside_it) {
    Rgb colour[COLS] = { 0 };
    draw_and_probe(fixture, colour);
    check_colour(colour[EMPTY_COL], WORLD);
    check_colour(colour[PLATE_COL], (Rgb){ 66, 38, 12 });
    check_colour(colour[BLANK_TEXT_COL], (Rgb){ 66, 38, 12 });
    check_colour(colour[SOLID_TEXT_COL], TEXT);
}

/* 0.6 darker leaves 80, 40, 0; the plate then makes 30, 20, 12 of it */
TEST_F(Overlay, dim_below_darkens_the_world_but_not_the_text) {
    Rgb colour[COLS] = { 0 };
    fixture->frame.layers[1].dim_below = 0.6f;
    draw_and_probe(fixture, colour);
    check_colour(colour[EMPTY_COL], (Rgb){ 80, 40, 0 });
    check_colour(colour[PLATE_COL], (Rgb){ 30, 20, 12 });
    check_colour(colour[SOLID_TEXT_COL], TEXT);
}

static bool overlay_setup(Overlay *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    if (!atlas_init(&fixture->atlas, CELL_W, CELL_H) || !grid_init(&fixture->world, COLS, 1) ||
        !grid_init(&fixture->overlay, COLS, 1)) {
        return false;
    }
    for (int32_t i = 0; i < CELL_W * CELL_H; i++) {
        fixture->atlas.bits[('#' - GLYPH_FIRST) * CELL_W * CELL_H + i] = 255;
    }
    grid_text(&fixture->world, (CellPos){ 0, 0 }, "####", WORLD);
    grid_put(&fixture->overlay, (CellPos){ PLATE_COL, 0 }, cell_glyph(GLYPH_PLATE, TEXT));
    grid_put(&fixture->overlay, (CellPos){ BLANK_TEXT_COL, 0 }, cell_of('.', TEXT));
    grid_put(&fixture->overlay, (CellPos){ SOLID_TEXT_COL, 0 }, cell_of('#', TEXT));
    glr_frame_push(&fixture->frame, &fixture->world, &fixture->atlas, (Vec2){ 0, 0 }, false);
    glr_frame_push(&fixture->frame, &fixture->overlay, &fixture->atlas, (Vec2){ 0, 0 }, true);
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->frame);
    return fixture->gl_open;
}

/* the shader's text and the card's textures have room for all of them */
TEST_F(Overlay, renderer_takes_as_many_layers_as_a_frame_holds) {
    hidden_gl_close();
    while (fixture->frame.count < GLR_MAX_LAYERS) {
        glr_frame_push(&fixture->frame, &fixture->overlay, &fixture->atlas, (Vec2){ 0, 0 }, true);
    }
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->frame);
    CHECK(fixture->gl_open);
}

static void overlay_teardown(Overlay *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    grid_free(&fixture->world);
    grid_free(&fixture->overlay);
    atlas_free(&fixture->atlas);
}

/* the colour of one pixel near the middle of each cell */
static void draw_and_probe(const Overlay *fixture, Rgb out_colour[COLS]) {
    const char *path = test_tmp_path("overlay.ppm");
    uint8_t pixels[FB_H][FB_W][3] = { 0 };
    glr_draw(&fixture->frame);
    REQUIRE(glr_read_ppm(path));
    FILE *file = fopen(path, "rb");
    REQUIRE(file);
    int32_t w = 0, h = 0, maxval = 0;
    bool read = fscanf(file, "P6 %d %d %d", &w, &h, &maxval) == 3 && w == FB_W && h == FB_H &&
                fgetc(file) != EOF && fread(pixels, sizeof pixels, 1, file) == 1;
    fclose(file);
    REQUIRE(read);
    for (int32_t col = 0; col < COLS; col++) {
        const uint8_t *rgb = pixels[CELL_H / 2][col * CELL_W + CELL_W / 2];
        out_colour[col] = (Rgb){ rgb[0], rgb[1], rgb[2] };
    }
}

static void check_colour(Rgb actual, Rgb expected) {
    CHECK_NEAR(actual.r, expected.r, COLOUR_TOLERANCE);
    CHECK_NEAR(actual.g, expected.g, COLOUR_TOLERANCE);
    CHECK_NEAR(actual.b, expected.b, COLOUR_TOLERANCE);
}
