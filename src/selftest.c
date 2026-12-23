#include "selftest.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "glr.h"
#include "platform.h"
#include "scene.h"

#define TEST_STEPS 300
#define BENCH_WARMUP_FRAMES 10
#define BENCH_FRAMES 120
#define FRAME_BUDGET_MS 4.0
#define EPS 1e-3f
#define JUMP_APEX_TOLERANCE_M 0.1f
#define WALK_TOLERANCE_M 0.01f
#define CENTRE_TOLERANCE_CELLS 2
#define TEST_FB_W 60                    /* a 10 x 3 grid of 6x12 cells */
#define TEST_FB_H 36
#define TEST_COLS 10
#define TEST_ROWS 3
#define TEST_PPM "build/test-glyph.ppm"
#define TEST_ATLAS "build/test-atlas.raw"

/* a failing CHECK reports and counts; the test goes on so its fixture is still freed at the end */
static int32_t failures;
#define CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); \
            failures++; \
        } \
    } while (0)

typedef struct { double mean, worst; } Timing;

static bool display_available(void);
static void test_rng_is_repeatable(void);
static void test_rng_unit_range(void);
static void test_settings_parse_values(void);
static void test_settings_reject_bad_lines(void);
static void test_settings_missing_file_is_default(void);
static void test_grid_put_stores_and_clips(void);
static void test_grid_text_clips_at_edge(void);
static void test_grid_hash_sees_change(void);
static void test_gravity_lands_on_terrain(void);
static void test_walk_covers_speed_times_time(void);
static void test_diagonal_walk_is_normalised(void);
static void test_jump_apex(void);
static void test_hill_and_checker(void);
static void test_view_centres_marker(void);
static void test_scene_is_deterministic(const Settings *st);
static void test_atlas_file_round_trip(void);
static void test_gl_glyph_lights_its_cell(void);
static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps);
static Timing timing_mean_worst(const double *ms, int32_t n);
static void bench_cpu(const Settings *st, ViewOut *out, double *out_total_ms);
static void bench_gpu(const Settings *st, ViewOut *out);

int selftest_run(const Settings *st) {
    failures = 0;
    test_rng_is_repeatable();
    test_rng_unit_range();
    test_settings_parse_values();
    test_settings_reject_bad_lines();
    test_settings_missing_file_is_default();
    test_grid_put_stores_and_clips();
    test_grid_text_clips_at_edge();
    test_grid_hash_sees_change();
    test_gravity_lands_on_terrain();
    test_walk_covers_speed_times_time();
    test_diagonal_walk_is_normalised();
    test_jump_apex();
    test_hill_and_checker();
    test_view_centres_marker();
    test_scene_is_deterministic(st);
    test_atlas_file_round_trip();
    test_gl_glyph_lights_its_cell();
    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    puts("test ok");
    return 0;
}

int bench_run(const Settings *st) {
    ViewOut out;
    if (!view_out_init(&out, st->fb_w / st->cell_w, st->fb_h / st->cell_h)) {
        return 1;
    }
    printf("bench: %dx%d px, %dx%d cells of %dx%d px (+ fine %dx%d), %d frames after %d warm-up\n", st->fb_w,
           st->fb_h, out.world.cols - 1, out.world.rows - 1, st->cell_w, st->cell_h, out.fine.cols - FINE_SCALE,
           out.fine.rows - FINE_SCALE, BENCH_FRAMES, BENCH_WARMUP_FRAMES);
    double total_ms = 0;
    bench_cpu(st, &out, &total_ms);
    bench_gpu(st, &out);
    printf("  total cpu sim + draw (default view)  %.3f ms  (budget %.1f ms)\n", total_ms, FRAME_BUDGET_MS);
    view_out_free(&out);
    return 0;
}

static bool display_available(void) { return getenv("DISPLAY") || getenv("WAYLAND_DISPLAY"); }

static void test_rng_is_repeatable(void) {
    Rng a, b;
    rng_seed(&a, 7);
    rng_seed(&b, 7);
    bool same = true;
    for (int32_t i = 0; i < 1000; i++) {
        same = same && rng_u32(&a) == rng_u32(&b);
    }
    CHECK(same, "rng: the same seed gives the same sequence");
}

static void test_rng_unit_range(void) {
    Rng r;
    rng_seed(&r, 3);
    bool in_range = true;
    for (int32_t i = 0; i < 1000; i++) {
        float f = rng_unit(&r);
        in_range = in_range && f >= 0 && f < 1;
    }
    CHECK(in_range, "rng_unit stays in [0, 1)");
}

static void test_settings_parse_values(void) {
    Settings s;
    settings_defaults(&s);
    CHECK(settings_parse_line(&s, "# a comment\n") && settings_parse_line(&s, "\n"), "comments and blanks");
    CHECK(settings_parse_line(&s, "view=side\n") && s.view == VIEW_SIDE, "view=side");
    CHECK(settings_parse_line(&s, "combat=1") && s.combat, "combat toggle");
    CHECK(settings_parse_line(&s, "cells_per_metre=12.5") && fabsf(s.cells_per_metre - 12.5f) < EPS, "float");
}

static void test_settings_reject_bad_lines(void) {
    Settings s;
    settings_defaults(&s);
    CHECK(!settings_parse_line(&s, "nosuchkey=1"), "unknown key is rejected");
    CHECK(!settings_parse_line(&s, "view=diagonal"), "unknown view is rejected");
    CHECK(!settings_parse_line(&s, "junk"), "a line without = is rejected");
}

static void test_settings_missing_file_is_default(void) {
    Settings s;
    settings_defaults(&s);
    CHECK(settings_load(&s, "build/does-not-exist.cfg") && s.fb_w == 1920, "missing file keeps defaults");
}

static void test_grid_put_stores_and_clips(void) {
    Grid g;
    if (!grid_init(&g, 4, 3)) {
        CHECK(false, "grid_init");
        return;
    }
    grid_put(&g, (CellPos){ 1, 2 }, cell_of('A', (Rgb){ 1, 2, 3 }));
    CHECK(g.cells[1 + 2 * 4].glyph == 'A' - GLYPH_FIRST && g.cells[1 + 2 * 4].b == 3, "stores glyph + colour");
    grid_put(&g, (CellPos){ 4, 0 }, cell_of('A', (Rgb){ 9, 9, 9 }));
    grid_put(&g, (CellPos){ -1, 0 }, cell_of('A', (Rgb){ 9, 9, 9 }));
    grid_put(&g, (CellPos){ 0, 3 }, cell_of('A', (Rgb){ 9, 9, 9 }));
    bool clipped = true;
    for (int32_t i = 0; i < 12; i++) {
        clipped = clipped && (i == 9 || g.cells[i].glyph == GLYPH_NONE);
    }
    CHECK(clipped, "out-of-range puts write nothing");
    CHECK(cell_of('\t', (Rgb){ 9, 9, 9 }).glyph == GLYPH_NONE, "a non-printable char is black");
    grid_free(&g);
}

static void test_grid_text_clips_at_edge(void) {
    Grid g;
    if (!grid_init(&g, 4, 1)) {
        CHECK(false, "grid_init");
        return;
    }
    grid_text(&g, (CellPos){ 2, 0 }, "xyz", (Rgb){ 5, 5, 5 });
    CHECK(g.cells[3].glyph == 'y' - GLYPH_FIRST && g.cells[2].glyph == 'x' - GLYPH_FIRST, "text lands");
    grid_free(&g);
}

static void test_grid_hash_sees_change(void) {
    Grid g;
    if (!grid_init(&g, 4, 3)) {
        CHECK(false, "grid_init");
        return;
    }
    uint32_t before = grid_hash(&g);
    grid_put(&g, (CellPos){ 0, 1 }, cell_of('!', (Rgb){ 0, 0, 0 }));
    CHECK(grid_hash(&g) != before, "one changed cell changes the hash");
    grid_free(&g);
}

static void test_gravity_lands_on_terrain(void) {
    World w;
    world_init(&w, 1);
    int32_t e = world_add_entity(&w, (Vec3){ 10, 10, 5 }, 0.3f, 1.7f);
    CHECK(e == 0 && w.nents == 1, "entity added");
    for (int32_t i = 0; i < 2 * SIM_HZ; i++) {                 /* a 5 m drop lands in about 1 s */
        world_step(&w, SIM_DT_S);
    }
    float ground = terrain_height(&w.terrain, 10, 10);
    CHECK(w.ents[0].grounded && fabsf(w.ents[0].pos.z - ground) < EPS, "lands on the terrain");
}

static void test_walk_covers_speed_times_time(void) {
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    entity_set_walk(&w.ents[0], (Vec2){ 1, 0 }, 3.0f);
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&w, SIM_DT_S);
    }
    CHECK(fabsf(w.ents[0].pos.x - 13.0f) < WALK_TOLERANCE_M, "1 s at 3 m/s moves 3 m");
}

static void test_diagonal_walk_is_normalised(void) {
    Entity e = { 0 };
    entity_set_walk(&e, (Vec2){ 1, 1 }, 6.0f);
    float speed = sqrtf(e.vel.x * e.vel.x + e.vel.y * e.vel.y);
    CHECK(fabsf(speed - 6.0f) < EPS, "diagonal input does not exceed the speed");
}

static void test_jump_apex(void) {
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 10, 10, 0 }, 0.3f, 1.7f);
    world_step(&w, SIM_DT_S);
    entity_jump(&w.ents[0]);
    float top = 0;
    for (int32_t i = 0; i < SIM_HZ; i++) {
        world_step(&w, SIM_DT_S);
        top = fmaxf(top, w.ents[0].pos.z);
    }
    float expected = JUMP_MPS * JUMP_MPS / (2 * GRAVITY_MPS2);          /* v^2 / 2g */
    CHECK(fabsf(top - expected) < JUMP_APEX_TOLERANCE_M, "jump apex is v^2/2g");
}

static void test_hill_and_checker(void) {
    World w;
    world_init(&w, 1);
    CHECK(terrain_height(&w.terrain, 64, 64) > 2.0f && terrain_height(&w.terrain, 5, 5) < 0.01f, "one hill");
    CHECK(!terrain_checker_light(0.5f, 0.5f) && terrain_checker_light(1.5f, 0.5f), "checker alternates per m");
}

static void test_view_centres_marker(void) {
    World w;
    world_init(&w, 1);
    world_add_entity(&w, (Vec3){ 20, 20, 0 }, 0.3f, 1.7f);
    Camera c = { { 20, 20 }, { 20, 20 }, 8 };
    ViewScene scene = { &w, &c, 1.0f };
    ViewOut out;
    if (!view_out_init(&out, 40, 20)) {
        CHECK(false, "view_out_init");
        return;
    }
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        view_draw(view_of((ViewKind)v), &scene, &out);
        int32_t lit = 0, ground = 0;
        int64_t col_sum = 0;
        for (int32_t i = 0; i < out.fine.cols * out.fine.rows; i++) {
            if (out.fine.cells[i].glyph) {
                lit++;
                col_sum += i % out.fine.cols;
            }
        }
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            ground += out.world.cells[i].glyph != GLYPH_NONE;
        }
        CHECK(lit > 0 && ground > 0, "the view draws the marker and the ground");
        CHECK(lit > 0 && llabs(col_sum / lit - out.fine.cols / 2) <= CENTRE_TOLERANCE_CELLS, "marker centred");
        CHECK(out.scroll.x >= 0 && out.scroll.x < 1 && out.scroll.y >= 0 && out.scroll.y < 1, "scroll in [0,1)");
    }
    view_out_free(&out);
}

static void test_scene_is_deterministic(const Settings *st) {
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        uint32_t a = scene_hash_after(st, (ViewKind)v, TEST_STEPS), b = scene_hash_after(st, (ViewKind)v, TEST_STEPS);
        CHECK(a != 0 && a == b, "same seed + script gives the same grids, with no NaN");
        printf("  %s view: grid hash %08x after %d steps\n", view_of((ViewKind)v)->name, a, TEST_STEPS);
    }
}

/* the atlas file layout the baker writes and the loader reads (a boundary assumption, pinned here) */
static void test_atlas_file_round_trip(void) {
    Atlas written, read = { 0 };
    if (!atlas_init(&written, 2, 3)) {
        CHECK(false, "atlas_init");
        return;
    }
    written.bits[(size_t)('#' - GLYPH_FIRST) * 6 + 4] = 255;
    FILE *f = fopen(TEST_ATLAS, "wb");
    if (f) {
        uint32_t header[3] = { 2, 3, GLYPH_COUNT };
        fwrite("ATL1", 1, 4, f);
        fwrite(header, 4, 3, f);
        fwrite(written.bits, 1, (size_t)GLYPH_COUNT * 6, f);
        fclose(f);
        CHECK(atlas_load(&read, TEST_ATLAS) && read.cw == 2 && read.ch == 3, "atlas loads with its dims");
        CHECK(read.bits && read.bits[(size_t)('#' - GLYPH_FIRST) * 6 + 4] == 255, "glyph bits survive");
        remove(TEST_ATLAS);
    } else {
        CHECK(false, "cannot write build/test-atlas.raw (run make from the repo root)");
    }
    atlas_free(&written);
    atlas_free(&read);
}

/* the GL glyph pass on a hidden window: one '#' must light pixels only inside its own cell, in its colour */
static void test_gl_glyph_lights_its_cell(void) {
    if (!display_available()) {
        puts("  gl picture: skipped (no display)");
        return;
    }
    Atlas world = { 0 }, fine = { 0 };
    ViewOut out = { 0 };
    bool opened = false;
    if (!atlas_init(&world, 6, 12) || !atlas_init(&fine, 3, 6) || !view_out_init(&out, TEST_COLS - 1, TEST_ROWS - 1)) {
        CHECK(false, "gl test fixture");
        goto done;
    }
    memset(world.bits + (size_t)('#' - GLYPH_FIRST) * 72, 255, 72);     /* '#' = a solid 6x12 block */
    grid_put(&out.world, (CellPos){ 3, 1 }, cell_of('#', (Rgb){ 10, 20, 30 }));
    PlatformConfig pc = { TEST_FB_W, TEST_FB_H, WINDOW_HIDDEN };
    GlrConfig gc = { TEST_FB_W, TEST_FB_H, out.world.cols, out.world.rows, out.fine.cols, out.fine.rows, true };
    opened = platform_open(pc);
    if (!opened || !glr_init(platform_gl_proc, gc, (AtlasPair){ &world, &fine })) {
        CHECK(false, "hidden GL window + offscreen renderer");
        goto done;
    }
    glr_draw(&out.world, &out.fine, (Vec2){ 0, 0 });
    CHECK(glr_read_ppm(TEST_PPM), "read back to ppm");
    FILE *f = fopen(TEST_PPM, "rb");
    if (f) {
        char magic[3] = { 0 };
        int32_t w = 0, h = 0, maxval = 0;
        int32_t lit = 0, outside = 0, wrong = 0;
        if (fscanf(f, "%2s %d %d %d", magic, &w, &h, &maxval) == 4 && fgetc(f) != EOF) {
            for (int32_t y = 0; y < h; y++) {
                for (int32_t x = 0; x < w; x++) {
                    int32_t r = fgetc(f), g = fgetc(f), b = fgetc(f);
                    if (!r && !g && !b) {
                        continue;
                    }
                    lit++;
                    outside += x < 18 || x >= 24 || y < 12 || y >= 24;
                    wrong += r != 10 || g != 20 || b != 30;
                }
            }
        }
        fclose(f);
        remove(TEST_PPM);
        CHECK(!strcmp(magic, "P6") && w == TEST_FB_W && h == TEST_FB_H, "ppm header");
        CHECK(lit == 72 && outside == 0 && wrong == 0, "'#' lights exactly its own 6x12 cell in its colour");
        printf("  gl picture: %s\n", glr_renderer());
    } else {
        CHECK(false, "ppm exists");
    }
    glr_shutdown();
done:
    if (opened) {
        platform_close();
    }
    view_out_free(&out);
    atlas_free(&world);
    atlas_free(&fine);
}

static uint32_t scene_hash_after(const Settings *st, ViewKind view, int32_t steps) {
    Scene s;
    scene_init(&s, st->seed, view, st->cells_per_metre);
    ViewOut out;
    if (!view_out_init(&out, st->fb_w / st->cell_w, st->fb_h / st->cell_h)) {
        return 0;
    }
    Input in = { 0 };
    for (int32_t i = 0; i < steps; i++) {
        scene_script(&in, s.world.step);
        scene_apply_input(&s, &in);
        scene_step(&s);
    }
    scene_draw(&s, 0.5f, &out);
    const Vec3 p = s.world.ents[s.marker].pos;
    uint32_t h = (isnan(p.x) || isnan(p.y) || isnan(p.z)) ? 0 : grid_hash(&out.world) ^ (grid_hash(&out.fine) * 31u);
    view_out_free(&out);
    return h;
}

static Timing timing_mean_worst(const double *ms, int32_t n) {
    Timing t = { 0, 0 };
    for (int32_t i = 0; i < n; i++) {
        t.mean += ms[i] / n;
        t.worst = ms[i] > t.worst ? ms[i] : t.worst;
    }
    return t;
}

static void bench_cpu(const Settings *st, ViewOut *out, double *out_total_ms) {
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
            step_ms[f] = (t1 - t0) * 1000;
        }
        for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
            s.view = (ViewKind)v;
            double v0 = platform_seconds();
            scene_draw(&s, 0.5f, out);
            if (f >= 0) {
                view_ms[v][f] = (platform_seconds() - v0) * 1000;
            }
        }
    }
    Timing step = timing_mean_worst(step_ms, BENCH_FRAMES);
    printf("  cpu  world_step            mean %.3f  worst %.3f ms\n", step.mean, step.worst);
    *out_total_ms = step.mean;
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        Timing t = timing_mean_worst(view_ms[v], BENCH_FRAMES);
        printf("  cpu  view %-8s draw     mean %.3f  worst %.3f ms\n", view_of((ViewKind)v)->name, t.mean, t.worst);
        if ((ViewKind)v == st->view) {
            *out_total_ms += t.mean;
        }
    }
}

static void bench_gpu(const Settings *st, ViewOut *out) {
    if (!display_available()) {
        puts("  gpu: skipped (no display)");
        return;
    }
    Atlas world = { 0 }, fine = { 0 };
    char path[64];
    atlas_path(st->cell_w, st->cell_h, path, sizeof path);
    bool ok = atlas_load(&world, path);
    atlas_path(st->cell_w / FINE_SCALE, st->cell_h / FINE_SCALE, path, sizeof path);
    ok = ok && atlas_load(&fine, path);
    PlatformConfig pc = { st->fb_w, st->fb_h, WINDOW_HIDDEN };
    GlrConfig gc = { st->fb_w, st->fb_h, out->world.cols, out->world.rows, out->fine.cols, out->fine.rows, true };
    ok = ok && platform_open(pc) && glr_init(platform_gl_proc, gc, (AtlasPair){ &world, &fine });
    if (ok) {
        Rng r;
        rng_seed(&r, 1);                                                  /* worst case: every cell has a glyph */
        for (int32_t i = 0; i < out->world.cols * out->world.rows; i++) {
            out->world.cells[i] = (Cell){ (uint8_t)(1 + rng_u32(&r) % (GLYPH_COUNT - 1)), 200, 200, 200 };
        }
        double gpu_ms[BENCH_FRAMES], submit_ms[BENCH_FRAMES];
        for (int32_t f = -BENCH_WARMUP_FRAMES; f < BENCH_FRAMES; f++) {
            double t0 = platform_seconds();
            glr_draw(&out->world, &out->fine, (Vec2){ 0.3f, 0.6f });
            if (f >= 0) {
                submit_ms[f] = (platform_seconds() - t0) * 1000;
                gpu_ms[f] = glr_gpu_ms();
            }
        }
        Timing gpu = timing_mean_worst(gpu_ms, BENCH_FRAMES), submit = timing_mean_worst(submit_ms, BENCH_FRAMES);
        printf("  gpu  glyph pass, full grid  mean %.3f  worst %.3f ms  (%s)\n", gpu.mean, gpu.worst, glr_renderer());
        printf("  cpu  upload + submit        mean %.3f  worst %.3f ms\n", submit.mean, submit.worst);
        glr_shutdown();
        platform_close();
    } else {
        puts("  gpu: skipped (atlas or GL init failed)");
    }
    atlas_free(&world);
    atlas_free(&fine);
}
