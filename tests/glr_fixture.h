/* glr_fixture: what the tests of glr share: gl_glr.c, test_atlas.c, gl_glr_sky.c. */
#ifndef GLR_FIXTURE_H
#define GLR_FIXTURE_H
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "glr.h"
#include "hidden_gl.h"
#include "view.h"
#include "view_layers.h"

#define FB_W 60 /* a 10 x 3 grid of 6x12 cells */
#define FB_H 36
#define COLS 10
#define ROWS 3
#define CELL_W 6
#define CELL_H 12
#define CELL_PX (CELL_W * CELL_H)
#define FINE_W (CELL_W / FINE_SCALE)
#define FINE_H (CELL_H / FINE_SCALE)
#define HERO_W (CELL_W / HERO_SCALE)
#define HERO_H (CELL_H / HERO_SCALE)
#define FINE_PX (FINE_W * FINE_H)
#define INK_COL 3 /* the one inked world cell */
#define INK_ROW 1
#define SOLID 255

typedef struct {
    Atlas world, fine, hero;
    ViewOut out;
    bool gl_open;
    bool lit; /* the frame carries `grade` */
    GlrGrade grade;
    bool overlay; /* the fine layer is drawn as an overlay */
} Picture;

typedef struct {
    int32_t x0, y0, x1, y1; /* x1, y1 exclusive */
} PixelRect;

typedef struct {
    Rgb colour;
    PixelRect rect;
} Probe;

typedef struct {
    int32_t lit;     /* every pixel that is not black */
    int32_t inside;  /* pixels of the probe's colour inside its rect */
    int32_t outside; /* pixels of the probe's colour outside it */
} PixelCount;

static const Rgb INK = { 10, 20, 30 };

static const Rgb FINE_INK = { 200, 100, 50 };

static const Rgb WHITE = { 255, 255, 255 };

static const PixelRect INK_CELL = { INK_COL * CELL_W, INK_ROW * CELL_H, (INK_COL + 1) * CELL_W,
                                    (INK_ROW + 1) * CELL_H };

static inline bool picture_setup(Picture *fixture);
static inline void picture_teardown(Picture *fixture);
static inline GlrFrame picture_frame(const Picture *picture);
static inline void make_glyph_solid(Atlas *atlas, char glyph);
static inline bool render_and_count(const Picture *picture, Probe probe, PixelCount *out_count);
static inline bool count_ppm_pixels(const char *path, Probe probe, PixelCount *out_count);
static inline bool render_and_read(const Picture *picture, PixelRect rect, Rgb *out_mean);

static inline bool picture_setup(Picture *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    bool ready = atlas_init(&fixture->world, CELL_W, CELL_H) &&
                 atlas_init(&fixture->fine, FINE_W, FINE_H) &&
                 atlas_init(&fixture->hero, HERO_W, HERO_H) &&
                 view_out_init(&fixture->out, COLS - 1, ROWS - 1);
    if (!ready) {
        return false;
    }
    make_glyph_solid(&fixture->world, '#');
    make_glyph_solid(&fixture->fine, '#');
    GlrFrame layout = picture_frame(fixture);
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &layout);
    return fixture->gl_open;
}

static inline void picture_teardown(Picture *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    view_out_free(&fixture->out);
    atlas_free(&fixture->world);
    atlas_free(&fixture->fine);
    atlas_free(&fixture->hero);
}

/* built by the function the game builds its frame with */
static inline GlrFrame picture_frame(const Picture *picture) {
    GlrFrame frame = { 0 };
    view_out_push_layers(&picture->out,
                         (ViewAtlases){ &picture->world, &picture->fine, &picture->hero }, &frame);
    frame.layers[1].overlay = picture->overlay;
    frame.lit = picture->lit;
    frame.grade = picture->grade;
    return frame;
}

static inline void make_glyph_solid(Atlas *atlas, char glyph) {
    size_t glyph_px = (size_t)atlas->cw * (size_t)atlas->ch;
    memset(atlas->bits + (size_t)(glyph - GLYPH_FIRST) * glyph_px, SOLID, glyph_px);
}

/* draws the picture's grids through the offscreen renderer and counts the read-back pixels */
static inline bool render_and_count(const Picture *picture, Probe probe, PixelCount *out_count) {
    const char *path = test_tmp_path("picture.ppm");
    GlrFrame frame = picture_frame(picture);
    glr_draw(&frame);
    return glr_read_ppm(path) && count_ppm_pixels(path, probe, out_count);
}

static inline bool count_ppm_pixels(const char *path, Probe probe, PixelCount *out_count) {
    *out_count = (PixelCount){ 0, 0, 0 };
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    char magic[3] = { 0 };
    int32_t w = 0, h = 0, maxval = 0;
    bool ok = fscanf(f, "%2s %d %d %d", magic, &w, &h, &maxval) == 4 && fgetc(f) != EOF;
    ok = ok && !strcmp(magic, "P6") && w == FB_W && h == FB_H;
    for (int32_t y = 0; ok && y < h; y++) {
        for (int32_t x = 0; x < w; x++) {
            int32_t r = fgetc(f), g = fgetc(f), b = fgetc(f);
            PixelRect rect = probe.rect;
            bool in_rect = x >= rect.x0 && x < rect.x1 && y >= rect.y0 && y < rect.y1;
            bool in_colour = r == probe.colour.r && g == probe.colour.g && b == probe.colour.b;
            out_count->lit += r || g || b;
            out_count->inside += in_colour && in_rect;
            out_count->outside += in_colour && !in_rect;
        }
    }
    fclose(f);
    return ok;
}

/* draws the picture and averages the read-back pixels of one rectangle */
static inline bool render_and_read(const Picture *picture, PixelRect rect, Rgb *out_mean) {
    const char *path = test_tmp_path("picture.ppm");
    GlrFrame frame = picture_frame(picture);
    glr_draw(&frame);
    FILE *f = glr_read_ppm(path) ? fopen(path, "rb") : NULL;
    static uint8_t px[FB_H][FB_W][3];
    long pixels = (long)sizeof px;
    bool ok = f && fseek(f, -pixels, SEEK_END) == 0 && fread(px, sizeof px, 1, f) == 1;
    if (f) {
        fclose(f);
    }
    int32_t sum[3] = { 0 }, count = 0;
    for (int32_t y = rect.y0; ok && y < rect.y1; y++) {
        for (int32_t x = rect.x0; x < rect.x1; x++) {
            for (int32_t i = 0; i < 3; i++) {
                sum[i] += px[y][x][i];
            }
            count++;
        }
    }
    if (ok) {
        *out_mean = (Rgb){ (uint8_t)(sum[0] / count), (uint8_t)(sum[1] / count),
                           (uint8_t)(sum[2] / count) };
    }
    return ok;
}
#endif
