#include "selftest.h"

#include <stdio.h>
#include <stdlib.h>

#include "glr.h"
#include "hud.h"
#include "platform.h"
#include "scene.h"

#define BENCH_WARMUP_FRAMES 10
#define BENCH_FRAMES 120
#define FRAME_BUDGET_MS 4.0
#define MS_PER_S 1000.0
#define HUD_BUDGET_DRAW_MS 0.05
#define HUD_COLS 160
#define HUD_ROWS 45

typedef struct {
    double mean, worst;
} Timing;

static bool display_available(void);
static Timing timing_of(const double *ms, int32_t n);
static double bench_cpu(const Settings *st, ViewOut *out);
static void bench_clear_resolve(const Settings *st, ViewOut *out);
static void ink_every_fine_cell(Grid *fine);
static void bench_gpu(const Settings *st, ViewOut *out);
static void bench_hud(void);
static bool open_offscreen(const Settings *st, const ViewOut *out, Atlas *world, Atlas *fine);
static void fill_every_cell(Grid *g);

int bench_run(const Settings *st) {
    ViewOut out;
    if (!view_out_init(&out, st->fb_w / st->cell_w, st->fb_h / st->cell_h)) {
        return 1;
    }
    printf("bench: %dx%d px, %dx%d cells of %dx%d px (+ fine %dx%d), %d frames "
           "after %d warm-up\n",
           st->fb_w, st->fb_h, out.world.cols - 1, out.world.rows - 1, st->cell_w, st->cell_h,
           out.fine.cols - FINE_SCALE, out.fine.rows - FINE_SCALE, BENCH_FRAMES,
           BENCH_WARMUP_FRAMES);
    double total_ms = bench_cpu(st, &out);
    bench_clear_resolve(st, &out);
    bench_hud();
    bench_gpu(st, &out);
    printf("  total cpu sim + draw (default view)  %.3f ms  (budget %.1f ms)\n", total_ms,
           FRAME_BUDGET_MS);
    view_out_free(&out);
    return 0;
}

static bool display_available(void) {
    return getenv("DISPLAY") || getenv("WAYLAND_DISPLAY");
}

static Timing timing_of(const double *ms, int32_t n) {
    Timing t = { 0, 0 };
    for (int32_t i = 0; i < n; i++) {
        t.mean += ms[i] / n;
        t.worst = ms[i] > t.worst ? ms[i] : t.worst;
    }
    return t;
}

/* returns the mean sim + draw ms of the default view */
static double bench_cpu(const Settings *st, ViewOut *out) {
    Scene s;
    scene_init(&s, st->seed, VIEW_TOPDOWN, st->cells_per_metre);
    Input in = { 0 };
    double step_ms[BENCH_FRAMES], view_ms[VIEW_KIND_COUNT][BENCH_FRAMES];
    for (int32_t f = -BENCH_WARMUP_FRAMES; f < BENCH_FRAMES; f++) {
        scene_script(&in, s.world.step);
        scene_apply_input(&s, &in);
        double t0 = platform_seconds();
        scene_step(&s);
        double t1 = platform_seconds();
        if (f >= 0) {
            step_ms[f] = (t1 - t0) * MS_PER_S;
        }
        for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
            s.view = (ViewKind)v;
            double v0 = platform_seconds();
            scene_draw(&s, 0.5f, out);
            if (f >= 0) {
                view_ms[v][f] = (platform_seconds() - v0) * MS_PER_S;
            }
        }
    }
    Timing step = timing_of(step_ms, BENCH_FRAMES);
    printf("  cpu  world_step            mean %.3f  worst %.3f ms\n", step.mean, step.worst);
    double total = step.mean;
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        Timing t = timing_of(view_ms[v], BENCH_FRAMES);
        printf("  cpu  view %-8s draw     mean %.3f  worst %.3f ms\n", view_of((ViewKind)v)->name,
               t.mean, t.worst);
        if ((ViewKind)v == st->view) {
            total += t.mean;
        }
    }
    return total;
}

/* the fixed cost of the draw contract, already inside the view draw lines above: clearing three
 * planes of both grids and resolving the figure grid against the world grid, for the scene as
 * it is and for the worst case of a figure cell over every world cell */
static void bench_clear_resolve(const Settings *st, ViewOut *out) {
    Scene s;
    scene_init(&s, st->seed, VIEW_TOPDOWN, st->cells_per_metre);
    double scene_ms[BENCH_FRAMES], inked_ms[BENCH_FRAMES];
    for (int32_t f = -BENCH_WARMUP_FRAMES; f < BENCH_FRAMES; f++) {
        scene_step(&s);
        scene_draw(&s, 0.5f, out);
        double t0 = platform_seconds();
        view_resolve_occlusion(out);
        grid_clear(&out->world);
        grid_clear(&out->fine);
        double t1 = platform_seconds();
        scene_draw(&s, 0.5f, out);
        ink_every_fine_cell(&out->fine);
        double t2 = platform_seconds();
        view_resolve_occlusion(out);
        grid_clear(&out->world);
        grid_clear(&out->fine);
        if (f >= 0) {
            scene_ms[f] = (t1 - t0) * MS_PER_S;
            inked_ms[f] = (platform_seconds() - t2) * MS_PER_S;
        }
    }
    Timing scene = timing_of(scene_ms, BENCH_FRAMES), inked = timing_of(inked_ms, BENCH_FRAMES);
    printf("  cpu  view_clear+resolve     mean %.3f  worst %.3f ms\n", scene.mean, scene.worst);
    printf("  cpu  view_clear+resolve, ink in every fine cell  mean %.3f  worst %.3f ms\n",
           inked.mean, inked.worst);
}

static void ink_every_fine_cell(Grid *fine) {
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        fine->cells[i] = cell_of('#', (Rgb){ 200, 200, 200 });
        fine->depth_m[i] = -DEPTH_FAR_M;
    }
}

static void bench_gpu(const Settings *st, ViewOut *out) {
    if (!display_available()) {
        puts("  gpu: skipped (no display)");
        return;
    }
    Atlas world = { 0 }, fine = { 0 };
    if (open_offscreen(st, out, &world, &fine)) {
        fill_every_cell(&out->world); /* worst case: every cell has ink */
        double gpu_ms[BENCH_FRAMES], submit_ms[BENCH_FRAMES];
        GlrFrame frame = { 0 };
        glr_frame_push(&frame, &out->world, &world, (Vec2){ 0.3f, 0.6f }, false);
        glr_frame_push(&frame, &out->fine, &fine, (Vec2){ 0.3f, 0.6f }, false);
        for (int32_t f = -BENCH_WARMUP_FRAMES; f < BENCH_FRAMES; f++) {
            double t0 = platform_seconds();
            glr_draw(&frame);
            if (f >= 0) {
                submit_ms[f] = (platform_seconds() - t0) * MS_PER_S;
            }
        }
        for (int32_t f = -BENCH_WARMUP_FRAMES; f < BENCH_FRAMES;
             f++) { /* synced: the query is in */
            glr_draw(&frame);
            glr_finish();
            if (f >= 0) {
                gpu_ms[f] = (double)glr_gpu_ms();
            }
        }
        Timing gpu = timing_of(gpu_ms, BENCH_FRAMES), submit = timing_of(submit_ms, BENCH_FRAMES);
        printf("  gpu  glyph pass, full grid  mean %.3f  worst %.3f ms  (%s)\n", gpu.mean,
               gpu.worst, glr_renderer());
        printf("  cpu  upload + submit        mean %.3f  worst %.3f ms\n", submit.mean,
               submit.worst);
        glr_shutdown();
        platform_close();
    } else {
        puts("  gpu: skipped (atlas or GL init failed)");
    }
    atlas_free(&world);
    atlas_free(&fine);
}

/* the full panel every frame, with a filled history: must stay under HUD_BUDGET_DRAW_MS */
static void bench_hud(void) {
    Grid g;
    if (!grid_init(&g, HUD_COLS, HUD_ROWS)) {
        return;
    }
    HudStats stats;
    hud_stats_init(&stats);
    HudInfo info = { "NVIDIA GeForce RTX 2050", "4.3", "topdown", 6.94f, 16, 48, 64, 300, 7, 5, 1 };
    double ms[BENCH_FRAMES];
    for (int32_t f = -BENCH_WARMUP_FRAMES; f < BENCH_FRAMES; f++) {
        hud_stats_record(&stats, (HudSample){ 6.9f, 0.3f, 0.5f, 0.2f, 0.3f });
        double t0 = platform_seconds();
        hud_draw(&g, HUD_FULL, &stats, &info);
        if (f >= 0) {
            ms[f] = (platform_seconds() - t0) * MS_PER_S;
        }
    }
    Timing t = timing_of(ms, BENCH_FRAMES);
    printf("  cpu  hud_draw full panel    mean %.3f  worst %.3f ms  (budget %.2f)\n", t.mean,
           t.worst, HUD_BUDGET_DRAW_MS);
    grid_free(&g);
}

static bool open_offscreen(const Settings *st, const ViewOut *out, Atlas *world, Atlas *fine) {
    char path[64];
    atlas_path(st->cell_w, st->cell_h, path, sizeof path);
    bool ok = atlas_load(world, path);
    atlas_path(st->cell_w / FINE_SCALE, st->cell_h / FINE_SCALE, path, sizeof path);
    ok = ok && atlas_load(fine, path);
    PlatformConfig pc = { st->fb_w, st->fb_h, WINDOW_HIDDEN };
    GlrConfig gc = { st->fb_w, st->fb_h, true };
    GlrFrame layout = { 0 };
    glr_frame_push(&layout, &out->world, world, (Vec2){ 0, 0 }, false);
    glr_frame_push(&layout, &out->fine, fine, (Vec2){ 0, 0 }, false);
    return ok && platform_open(pc) && glr_init(platform_gl_proc, gc, &layout);
}

static void fill_every_cell(Grid *g) {
    Rng r;
    rng_seed(&r, 1);
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        g->cells[i] = (Cell){ (uint8_t)(1 + rng_u32(&r) % (GLYPH_COUNT - 1)), 200, 200, 200 };
    }
}
