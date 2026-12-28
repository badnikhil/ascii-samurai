/* main: settings + arguments, then one of the two loops round the app: the window with the fixed
 * 60 Hz step and render interpolation, or a headless run with stills, a film or a sound file. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "almanac.h"
#include "app.h"
#include "celestial.h"
#include "loop_gap.h"
#include "platform.h"
#include "stopwatch.h"
#include "trick_costs.h"
#include "wav.h"

#define FRAMES_TO_SETTLE 20
#define RATE_HZ 144 /* of the screen that --rate asks for */
#define RATE_SETTLES 300
#define RATE_SLOW_MS 6.9f
#define DEG (PI_F / 180)
#define STEP_SOUND_FRAMES (SOUND_HZ / SIM_HZ)

typedef struct { /* what a headless run has open besides the app */
    bool is_drawn;
    FILE *film;                       /* or NULL */
    Wav wav;                          /* its file is NULL when none is asked for */
    float *gpu_ms, *cpu_ms, *both_ms; /* per frame, in one block that gpu_ms owns */
    float *apart_ms;                  /* there too: since the picture before, for --rate */
    double picture_s;
    double sum_step_ms, sum_draw_ms;
    uint8_t *first_picture, *last_picture; /* of a take; owned, one block */
} HeadlessRun;

static int run_headless(App *app);
static void hold_orbit(App *app, int32_t frame);
static bool film_frame(FILE *film);
static void mix_for_card(void *sound, float *out_stereo, int32_t frames);
static bool save_recording(const App *app);
static bool headless_play(App *app, HeadlessRun *run);
static bool headless_open(HeadlessRun *run, const Args *a);
static bool headless_close(HeadlessRun *run, const Args *a);
static float headless_step(App *app, HeadlessRun *run, float shown);
static void note_rate(HeadlessRun *run, int32_t frame);
static void print_rate(HeadlessRun *run, int32_t frames);
static void note_times(App *app, HeadlessRun *run, int32_t frame);
static void dump_stills(const Args *a, int32_t frame);
static bool keep_for_loop(const App *app, HeadlessRun *run, int32_t frame);
static void print_summary(const App *app, HeadlessRun *run, double took_s);
static void print_sim_summary(const Sim *sim);
static void print_frame_times(float *cpu_ms, float *gpu_ms, float *both, int32_t frames);
static void print_times(float *ms, int32_t count);
static int smaller_first(const void *a, const void *b);
static int run_window(App *app);
static void window_frame(App *app, double elapsed_s);

int main(int argc, char **argv) {
    App *app = calloc(1, sizeof *app);
    if (!app) {
        fprintf(stderr, "main: cannot allocate the app\n");
        return 1;
    }
    settings_defaults(&app->ui.settings);
    settings_load(&app->ui.settings, SETTINGS_PATH, stderr); /* a bad line warns; the game starts */
    app->ui.settings_path = SETTINGS_PATH;
    if (!args_parse(&app->args, &app->ui, argc, argv)) {
        args_usage(stderr);
        free(app);
        return 2;
    }
    if (!app->args.headless) { /* stills and tests keep the card they were given */
        platform_prefer_nvidia(PLATFORM_NVIDIA_DRIVER);
    }
    int rc = 1;
    if (app->args.almanac_day) {
        almanac_print(stdout, app->args.almanac_day, SITE_LATITUDE_RAD);
        rc = 0;
    } else if (app_init(app)) {
        rc = app->args.headless ? run_headless(app) : run_window(app);
        if (!save_recording(app)) {
            rc = 1;
        }
        app_free(app);
    }
    free(app);
    return rc;
}

static void mix_for_card(void *sound, float *out_stereo, int32_t frames) {
    sound_mix(sound, out_stereo, frames);
}

static bool save_recording(const App *app) {
    const char *path = app->args.record_path;
    if (!path || app->script.count == 0) { /* no steps: an older recording there is kept */
        return true;
    }
    if (!input_script_save(&app->script, path)) {
        return false;
    }
    printf("recorded %u steps to %s\n", app->script.count, path);
    if (app->script.dropped) {
        printf("the script was full: the last %u steps are not in it\n", app->script.dropped);
    }
    return true;
}

static int run_headless(App *app) {
    const Args *a = &app->args;
    HeadlessRun run = { .is_drawn = a->ndump > 0 || a->film_path };
    if (run.is_drawn && !app_open_renderer(app, WINDOW_HIDDEN)) {
        return 1;
    }
    const bool is_done = headless_open(&run, a) && headless_play(app, &run);
    return headless_close(&run, a) && is_done ? 0 : 1; /* closed whatever has failed */
}

/* False when the film stopped before its end. */
static bool headless_play(App *app, HeadlessRun *run) {
    const Args *a = &app->args;
    const double start_s = platform_seconds();
    float shown = 1; /* of the last step: all of it, but in a film whose time runs slower */
    for (int32_t f = 0; f < a->frames; f++) {
        shown = headless_step(app, run, shown);
        hold_orbit(app, f);
        if (a->costs) {
            app->costs_off = trick_costs_off(f);
        }
        app_draw(app, shown);
        if (run->is_drawn) {
            app_submit(app);
            if (a->rate) {
                glr_stay_two_ahead();
                note_rate(run, f);
            } else { /* no swap here: finish so the GPU timer and the still are complete */
                glr_finish();
            }
        }
        if (run->film && !film_frame(run->film)) {
            return false;
        }
        note_times(app, run, f);
        dump_stills(a, f);
        if (a->has_take && run->is_drawn && !keep_for_loop(app, run, f)) {
            return false;
        }
    }
    print_summary(app, run, platform_seconds() - start_s);
    return true;
}

/* False when a file cannot be written; headless_close closes what is open then. */
static bool headless_open(HeadlessRun *run, const Args *a) {
    run->film = a->film_path ? fopen(a->film_path, "wb") : NULL;
    if (a->film_path && !run->film) {
        fprintf(stderr, "main: cannot write %s\n", a->film_path);
        return false;
    }
    const int32_t room = a->frames > 0 ? a->frames : 1;
    run->gpu_ms = calloc((size_t)room * 4, sizeof *run->gpu_ms);
    if (!run->gpu_ms) {
        return false;
    }
    run->cpu_ms = run->gpu_ms + room;
    run->both_ms = run->cpu_ms + room;
    run->apart_ms = run->both_ms + room;
    return !a->wav_path || wav_open(&run->wav, a->wav_path);
}

static bool headless_close(HeadlessRun *run, const Args *a) {
    free(run->gpu_ms);
    free(run->first_picture);
    const bool film_is_whole = !run->film || fclose(run->film) == 0;
    if (!film_is_whole) {
        fprintf(stderr, "main: %s is not whole\n", a->film_path);
    }
    const bool wav_is_whole = !run->wav.file || wav_close(&run->wav, a->wav_path);
    if (run->is_drawn) {
        glr_shutdown();
        platform_close();
    }
    return film_is_whole && wav_is_whole;
}

/* The step of a frame, if one is due, and its sound. Returns how much of the last step is shown. */
static float headless_step(App *app, HeadlessRun *run, float shown) {
    shown += run->film        ? ui_pace(&app->ui, &app->scene)
             : app->args.rate ? (float)SIM_HZ / RATE_HZ
                              : 1;
    if (shown > 1) {
        shown -= 1;
        if (app->args.play_path || app->args.has_take) {
            app_run_steps(app, 1);
        } else {
            app_step_built_in_script(app);
        }
    }
    if (run->wav.file) {
        float stereo[STEP_SOUND_FRAMES * SOUND_CHANNELS];
        sound_mix(&app->sound, stereo, STEP_SOUND_FRAMES);
        wav_write(&run->wav, stereo, STEP_SOUND_FRAMES);
    }
    return shown;
}

static void note_rate(HeadlessRun *run, int32_t frame) {
    const double now = platform_seconds();
    run->apart_ms[frame] = (float)((now - run->picture_s) * MS_PER_S);
    run->picture_s = now;
}

static void print_rate(HeadlessRun *run, int32_t frames) {
    const int32_t count = frames - RATE_SETTLES;
    if (count < 1) {
        printf("rate: at least %d pictures are needed\n", RATE_SETTLES + 1);
        return;
    }
    float *apart_ms = run->apart_ms + RATE_SETTLES;
    double sum_ms = 0;
    int32_t slow = 0;
    for (int32_t i = 0; i < count; i++) {
        sum_ms += (double)apart_ms[i];
        slow += apart_ms[i] > RATE_SLOW_MS;
    }
    printf("rate: %.0f pictures a second, %.1f %% slower than %.1f ms; ", MS_PER_S * count / sum_ms,
           100.0 * slow / count, (double)RATE_SLOW_MS);
    print_times(apart_ms, count);
}

static void note_times(App *app, HeadlessRun *run, int32_t frame) {
    app_record_frame_stats(app);
    run->gpu_ms[frame] = glr_gpu_ms();
    run->cpu_ms[frame] = (float)(app->ms_step + app->ms_draw + app->ms_submit);
    if (app->args.costs) {
        trick_costs_note(frame, run->gpu_ms[frame], run->cpu_ms[frame]);
    }
    run->sum_step_ms += app->ms_step;
    run->sum_draw_ms += app->ms_draw;
    if (app->args.budget_ms > 0 && frame % SIM_HZ == 0) {
        const Quality *q = &app->look.quality;
        printf("%3d s: %5.2f ms, quality %.2f %.2f %.2f %.2f\n", frame / SIM_HZ, (double)q->work_ms,
               (double)q->of[0], (double)q->of[1], (double)q->of[2], (double)q->of[3]);
    }
}

static void dump_stills(const Args *a, int32_t frame) {
    for (int32_t i = 0; i < a->ndump; i++) {
        if (a->dump_frame[i] == frame && !glr_read_ppm(a->dump_path[i])) {
            fprintf(stderr, "main: cannot write %s\n", a->dump_path[i]);
        }
    }
}

/* A reel begins again after its last picture: how far that one is from the first. */
static bool keep_for_loop(const App *app, HeadlessRun *run, int32_t frame) {
    const int32_t w = app->ui.settings.fb_w, h = app->ui.settings.fb_h;
    const size_t bytes = (size_t)w * (size_t)h * 3;
    if (frame == 0) {
        run->first_picture = malloc(2 * bytes);
        run->last_picture = run->first_picture ? run->first_picture + bytes : NULL;
        return run->first_picture && glr_read_pixels(run->first_picture);
    }
    if (frame != app->args.frames - 1) {
        return true;
    }
    if (!glr_read_pixels(run->last_picture)) {
        return false;
    }
    const LoopGap gap = loop_gap(run->first_picture, run->last_picture, w, h);
    printf("loop: from the last picture to the first %.2f of 255 on the mean, %.1f in the worst "
           "square of %d pixels (at %d, %d); brightness %.2f and %.2f\n",
           (double)gap.mean, (double)gap.worst, LOOP_SQUARE_PX, gap.worst_x, gap.worst_y,
           (double)gap.last_bright, (double)gap.first_bright);
    return true;
}

static void print_summary(const App *app, HeadlessRun *run, double took_s) {
    const int32_t frames = app->args.frames;
    printf("%d steps in %.2f s: cpu step %.3f ms, draw %.3f ms; grid hash %08x\n", frames, took_s,
           run->sum_step_ms / frames, run->sum_draw_ms / frames, view_out_hash(&app->out));
    print_sim_summary(&app->scene.sim);
    if (app->args.costs) {
        trick_costs_print();
    }
    if (app->args.rate) { /* the other times hold the waiting */
        print_rate(run, frames);
        return;
    }
    if (run->is_drawn) {
        print_frame_times(run->cpu_ms, run->gpu_ms, run->both_ms, frames);
    }
}

static bool film_frame(FILE *film) {
    const bool ok = glr_write_ppm(film);
    if (!ok) {
        fprintf(stderr, "main: the film stopped\n");
    }
    return ok;
}

/* the camera where the arguments put it, whatever the script does */
static void hold_orbit(App *app, int32_t frame) {
    const Args *a = &app->args;
    Orbit *orbit = &app->scene.orbit;
    if (!a->has_orbit) {
        return;
    }
    const float turned_deg = a->turn_deg_per_s * (float)frame * SIM_DT_S;
    orbit->yaw_rad = remainderf((a->yaw_deg + turned_deg) * DEG, TAU_F);
    orbit->held_pitch = a->pitch_deg * DEG;
    orbit->distance_m = orbit->prev_distance_m = orbit->wanted_m = a->distance_m;
    orbit->kick = orbit->prev_kick = 0;
}

/* The sim knows no view: without --play the same seed and frame count print the same line in every
 * view. A script holds the keys, and the world view turns them to its camera: it gives the same run
 * only in the view it was made in. */
static void print_sim_summary(const Sim *sim) {
    const SimClock *clock = sim_clock(sim);
    ClockTime time = clock_time_of_day(clock);
    printf("sim: seed %u, step %u, %.2f s simulated, clock %02d:%02d:%02d day %d year %d, "
           "sim hash %08x\n",
           sim_seed(sim), sim_step_count(sim), sim_time_s(sim), time.hour, time.minute, time.second,
           clock->day_of_year, clock->year, sim_hash(sim));
}

/* Sorts them. Both together = as if the processor waited for the card, which it does not: the most
 * a frame can take. The first frames, in which the drivers still set up, do not count. */
static void print_frame_times(float *cpu_ms, float *gpu_ms, float *both, int32_t frames) {
    const int32_t skip = frames > 4 * FRAMES_TO_SETTLE ? FRAMES_TO_SETTLE : 0,
                  count = frames - skip;
    if (count < 1) {
        return;
    }
    for (int32_t i = skip; i < frames; i++) {
        both[i] = cpu_ms[i] + gpu_ms[i];
    }
    printf("gpu on %s: ", glr_renderer_short());
    print_times(gpu_ms + skip, count);
    printf("cpu, step to submit: ");
    print_times(cpu_ms + skip, count);
    printf("together: ");
    print_times(both + skip, count);
}

static void print_times(float *ms, int32_t count) {
    qsort(ms, (size_t)count, sizeof *ms, smaller_first);
    printf("half of the frames within %.2f ms, 99 of 100 within %.2f ms\n", (double)ms[count / 2],
           (double)ms[(count - 1) * 99 / 100]);
}

static int smaller_first(const void *a, const void *b) {
    const float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}

static int run_window(App *app) {
    if (!app_open_renderer(app, app->ui.settings.fullscreen ? WINDOW_FULLSCREEN : WINDOW_SHOWN)) {
        return 1;
    }
    platform_open_sound(mix_for_card, &app->sound);
    hold_orbit(app, 0); /* where it starts: he can turn and zoom from there */
    if (scene_is_world_view(&app->scene)) {
        input_aim_ahead(app->input);
    }
    double prev = platform_seconds();
    while (!input_frame_pressed(app->input, ACT_QUIT)) {
        double now = platform_seconds();
        window_frame(app, now - prev);
        prev = now;
    }
    ui_close(&app->ui);
    glr_shutdown();
    platform_close();
    return 0;
}

static void window_frame(App *app, double elapsed_s) {
    platform_poll(app->input);
    int32_t steps = ui_frame(&app->ui, app->input, &app->scene, elapsed_s);
    if (scene_is_world_view(&app->scene) && !menu_is_open(&app->ui.menu)) {
        showcase_frame(&app->showcase, app->input, &app->look, (float)elapsed_s);
    }
    platform_set_fullscreen(app->ui.settings.fullscreen);
    platform_show_pointer(menu_is_open(&app->ui.menu));
    app->is_hushed = ui_is_paused(&app->ui) || !platform_has_focus();
    app_run_steps(app, steps);
    if (app->is_hushed) {
        app_hush(app);
    }
    app_draw(app, timestep_alpha(&app->ui.clock));
    int32_t w, h;
    platform_drawable_size(&w, &h);
    glr_set_window(w, h);
    app_submit(app);
    platform_swap();
    app_record_frame_stats(app);
}
