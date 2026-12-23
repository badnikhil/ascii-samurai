/* The shadows: collecting what casts one, and the whole picture sent and drawn with and without
 * them. Scene shadows late in the afternoon: hills in the way of the light, and all her parts,
 * posts and stones asked for every cell.
 *
 * On the CPU the first line and the difference of the two submit lines may cost 0.12 ms together.
 * One run of a submit line is off by more than that: compare the medians of several. The GL lines
 * need a display, like those of bench_glr.c. */
#include "bench.h"

#include "eye.h"
#include "hidden_gl.h"
#include "scene.h"
#include "settings.h"
#include "view_layers.h"
#include "view_shadows.h"

#define US_PER_MS 1e3
#define PATH_CHARS 64
#define DRAW_ALPHA 0.5f
#define SOLSTICE_DAY 172
#define LATE_HOUR 17.5
#define COLLECT_BUDGET_US 10

typedef enum { TIME_SUBMIT, TIME_GPU } Timed;

typedef struct {
    Atlas world, fine, hero;
    Scene scene;
    ViewOut out;
    GlrFrame frame;
    bool gl_open;
} Late;

static void time_picture(Bench *bench, ViewKind view, bool has_shadows, Timed timed);
static bool late_open(Late *late, Bench *bench, ViewKind view);
static void late_close(Late *late);
static bool load_atlases(const Settings *settings, Late *late);
static bool scene_open(Scene *scene, const Settings *settings, ViewKind view);

BENCH(shadow_collect, "view_cast_shadows (her body, 6 things)", BENCH_PART, COLLECT_BUDGET_US) {
    Settings settings;
    Scene scene;
    static Shadows shadows;
    settings_defaults(&settings);
    if (!scene_open(&scene, &settings, VIEW_TOPDOWN)) {
        return; /* timed nothing: the run fails */
    }
    ViewOut out;
    if (view_out_init(&out, settings.fb_w / settings.cell_w, settings.fb_h / settings.cell_h)) {
        const Vec3 feet = scene.sim.world.ents[scene.marker].pos;
        const Camera camera = { feet, feet, settings.cells_per_metre };
        const ViewScene seen = { .sim = &scene.sim, .camera = &camera, .focus = feet };
        const ViewFrame frame = view_frame_make(VIEW_TOPDOWN, &seen, &out.world);
        while (bench_next_frame(bench)) {
            bench_begin(bench);
            view_cast_shadows(&seen, &frame, &shadows);
            bench_keep(&shadows);
            bench_end(bench);
        }
        view_out_free(&out);
    }
    scene_shutdown(&scene);
}

BENCH(shadow_submit, "glr upload + submit, top-down, shadows", BENCH_PART, BENCH_NO_BUDGET) {
    time_picture(bench, VIEW_TOPDOWN, true, TIME_SUBMIT);
}

BENCH(shadow_submit_none, "glr upload + submit, top-down, no shadows", BENCH_PART,
      BENCH_NO_BUDGET) {
    time_picture(bench, VIEW_TOPDOWN, false, TIME_SUBMIT);
}

BENCH(shadow_gpu_topdown, "gpu picture, top-down, shadows", BENCH_PART, BENCH_NO_BUDGET) {
    time_picture(bench, VIEW_TOPDOWN, true, TIME_GPU);
}

BENCH(shadow_gpu_topdown_none, "gpu picture, top-down, no shadows", BENCH_PART, BENCH_NO_BUDGET) {
    time_picture(bench, VIEW_TOPDOWN, false, TIME_GPU);
}

BENCH(shadow_gpu_side, "gpu picture, side, shadows", BENCH_PART, BENCH_NO_BUDGET) {
    time_picture(bench, VIEW_SIDE, true, TIME_GPU);
}

BENCH(shadow_gpu_side_none, "gpu picture, side, no shadows", BENCH_PART, BENCH_NO_BUDGET) {
    time_picture(bench, VIEW_SIDE, false, TIME_GPU);
}

static void time_picture(Bench *bench, ViewKind view, bool has_shadows, Timed timed) {
    static Late late;
    late = (Late){ 0 };
    if (late_open(&late, bench, view)) {
        late.frame.shadows = has_shadows ? &late.out.shadows : NULL;
        while (bench_next_frame(bench)) {
            if (timed == TIME_SUBMIT) {
                bench_begin(bench);
            }
            glr_draw(&late.frame);
            if (timed == TIME_SUBMIT) {
                bench_end(bench);
            }
            glr_finish(); /* untimed; the next frame starts with the GPU idle, as after a swap */
            if (timed == TIME_GPU) {
                bench_sample_us(bench, (double)glr_gpu_ms() * US_PER_MS);
            }
        }
        bench_note(bench, glr_renderer_short());
    }
    late_close(&late);
}

static bool late_open(Late *late, Bench *bench, ViewKind view) {
    Settings settings;
    settings_defaults(&settings);
    if (!hidden_gl_display_available()) {
        bench_skip(bench, "no display");
        return false;
    }
    if (!load_atlases(&settings, late) || !scene_open(&late->scene, &settings, view) ||
        !view_out_init(&late->out, settings.fb_w / settings.cell_w,
                       settings.fb_h / settings.cell_h)) {
        return false;
    }
    scene_draw(&late->scene, DRAW_ALPHA, &late->out);
    view_out_push_layers(&late->out, (ViewAtlases){ &late->world, &late->fine, &late->hero },
                         &late->frame);
    const SkyLight *light = sim_sky(&late->scene.sim);
    const Eye eye = eye_used_to(light);
    late->frame.lit = true;
    late->frame.grade = eye_grade(&eye, light, NIGHT_DARK, view);
    late->gl_open = hidden_gl_open((FramebufferSize){ settings.fb_w, settings.fb_h }, &late->frame);
    return late->gl_open;
}

static void late_close(Late *late) {
    if (late->gl_open) {
        hidden_gl_close();
    }
    view_out_free(&late->out);
    scene_shutdown(&late->scene);
    atlas_free(&late->world);
    atlas_free(&late->fine);
    atlas_free(&late->hero);
}

static bool load_atlases(const Settings *settings, Late *late) {
    Atlas *const atlases[] = { &late->world, &late->fine, &late->hero };
    const int32_t finer[] = { 1, FINE_SCALE, HERO_SCALE };
    for (int32_t i = 0; i < 3; i++) {
        char path[PATH_CHARS];
        atlas_path(settings->cell_w / finer[i], settings->cell_h / finer[i], path, sizeof path);
        if (!atlas_load(atlases[i], path)) {
            return false;
        }
    }
    return true;
}

static bool scene_open(Scene *scene, const Settings *settings, ViewKind view) {
    const SceneConfig config = {
        scene_find("shadows"), { .seed = settings->seed }, view, settings->cells_per_metre
    };
    if (!scene_init(scene, &config)) {
        return false;
    }
    scene_start_at(scene, SOLSTICE_DAY, LATE_HOUR * CLOCK_HOUR_S);
    return true;
}
