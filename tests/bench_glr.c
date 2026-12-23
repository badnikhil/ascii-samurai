/* The GL lines: the glyph pass at the default settings with ink in every cell, which is
 * its worst case. They need a display for the hidden window and are skipped without one.
 *
 * The submit line waits for the GPU between frames, outside the timed scope. Submitting
 * frame after frame with no swap fills the driver's queue, and the wait for it lands in
 * the next submit: 1.5 to 3.5 ms every 7th to 21st frame on the RTX 2050, 0.7 ms every
 * other frame on the Radeon, on a 0.02 ms upload. The game swaps once per frame. */
#include "bench.h"

#include "glr.h"
#include "hidden_gl.h"
#include "rng.h"
#include "settings.h"
#include "view_layers.h"

#define US_PER_MS 1e3
#define PATH_CHARS 64
#define FILL_SEED 1
#define FILL_BRIGHTNESS 200

typedef struct {
    Atlas world, fine;
    ViewOut out;
    GlrFrame frame;
    bool gl_open;
} FullScreen;

static const Vec2 SCROLL = { 0.3f, 0.6f };

static bool full_screen_open(FullScreen *screen, Bench *bench);
static void full_screen_close(FullScreen *screen);
static bool load_atlases(const Settings *settings, Atlas *out_world, Atlas *out_fine);
static void ink_every_cell(Grid *grid);

BENCH(glr_submit, "glr upload + submit (every cell inked)", BENCH_SUBMIT, BENCH_NO_BUDGET) {
    FullScreen screen = { 0 };
    if (full_screen_open(&screen, bench)) {
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            glr_draw(&screen.frame);
            bench_end(bench);
            glr_finish(); /* untimed: the next frame starts with the GPU idle, as after a swap */
        }
        bench_note(bench, glr_renderer_short());
    }
    full_screen_close(&screen);
}

BENCH(glr_gpu, "gpu glyph pass (every cell inked)", BENCH_GPU, BENCH_NO_BUDGET) {
    FullScreen screen = { 0 };
    if (full_screen_open(&screen, bench)) {
        while (bench_next_frame(bench)) {
            glr_draw(&screen.frame);
            glr_finish(); /* the timer query of this draw is in before it is read */
            bench_sample_us(bench, (double)glr_gpu_ms() * US_PER_MS);
        }
        bench_note(bench, glr_renderer_short());
    }
    full_screen_close(&screen);
}

/* Only a missing display skips the line. After any other failure it has timed nothing, which
 * fails the run. Close in either case. */
static bool full_screen_open(FullScreen *screen, Bench *bench) {
    Settings settings;
    settings_defaults(&settings);
    if (!hidden_gl_display_available()) {
        bench_skip(bench, "no display");
        return false;
    }
    if (!load_atlases(&settings, &screen->world, &screen->fine) ||
        !view_out_init(&screen->out, settings.fb_w / settings.cell_w,
                       settings.fb_h / settings.cell_h)) {
        return false;
    }
    ink_every_cell(&screen->out.world);
    screen->out.scroll = SCROLL;
    view_out_push_layers(&screen->out, (ViewAtlases){ &screen->world, &screen->fine },
                         &screen->frame);
    screen->frame.lit = true;
    screen->frame.grade =
        (GlrGrade){ { 8, 8, 8 }, { 0.1f, 0.1f, 0.1f }, { 0.1f, 0.1f, 0.1f }, 0.5f };
    FramebufferSize size = { settings.fb_w, settings.fb_h };
    screen->gl_open = hidden_gl_open(size, &screen->frame);
    return screen->gl_open;
}

static void full_screen_close(FullScreen *screen) {
    if (screen->gl_open) {
        hidden_gl_close();
    }
    view_out_free(&screen->out);
    atlas_free(&screen->world);
    atlas_free(&screen->fine);
}

static bool load_atlases(const Settings *settings, Atlas *out_world, Atlas *out_fine) {
    char path[PATH_CHARS];
    atlas_path(settings->cell_w, settings->cell_h, path, sizeof path);
    if (!atlas_load(out_world, path)) {
        return false;
    }
    atlas_path(settings->cell_w / FINE_SCALE, settings->cell_h / FINE_SCALE, path, sizeof path);
    return atlas_load(out_fine, path);
}

static void ink_every_cell(Grid *grid) {
    Rng rng;
    rng_seed(&rng, FILL_SEED);
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        uint8_t glyph = (uint8_t)(1 + rng_u32(&rng) % (GLYPH_COUNT - 1));
        grid->cells[i] = (Cell){ glyph, FILL_BRIGHTNESS, FILL_BRIGHTNESS, FILL_BRIGHTNESS };
    }
}
