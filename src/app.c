#include "app.h"

#include <math.h>
#include <stdio.h>

#include "crew.h"
#include "look_blow.h"
#include "look_swim.h"
#include "platform.h"
#include "scene_panel.h"
#include "stopwatch.h"
#include "view_layers.h"

#define PATH_CHARS 64
#define SCRIPT_MAX_STEPS (30 * 60 * SIM_HZ) /* half an hour of play, about 14 MB */
#define HUD_CELL_W 12 /* the HUD reads better at the larger atlas size on 1920x1080 */
#define HUD_CELL_H 24
/* a smaller picture halves the HUD cells, or the panels do not fit */
#define HUD_FULL_CELL_MIN_FB_W 960
#define HUD_FULL_CELL_MIN_FB_H 540
/* TASTE: a take is heard from so far on the way from its camera to her, as a film is: at the camera
 * her steps would be lost for most of her way, at her ears she would never come nearer. From a far
 * camera it goes on towards her until it is so near, but never past the last share. */
#define MICROPHONE_TO_HER 0.65f
#define MICROPHONE_OFF_HER_M 1.2f
#define MICROPHONE_TO_HER_MOST 0.85f
#define MICROPHONE_LEAVES_M 1.5f /* she is no farther before the camera: it lets go of her, */
#define MICROPHONE_BEHIND (-3.0f) /* and is so many times as far off on the other side */
/* what each adds to a picture of the RTX 2050 as it begins */
#define STRIKE_MS 0.5f
#define CALLED_RAIN_MS 1.0f /* other rain comes so slowly that quality_watch keeps up */
#define GRASS_FIRE_MS 0.7f
#define BURNING_THINGS_MS 0.3f /* wood, or cloth: more flames; by guess */
#define HANDS 3 /* threads that help with a picture: with ours one for each core */

static void use_baked_cell_size(Settings *s);
static bool load_glyphs(Atlas *atlas, int32_t cell_w, int32_t cell_h);
static bool open_pictures(App *app);
static bool open_input(App *app);
static bool open_hud(App *app);
static bool start_world(App *app);
static bool go_to_wanted_place(App *app);
static void app_hear(App *app);
static void run_take_up(App *app);
static Vec3 microphone_at(const App *app);
static void leave_out_water(SoundStep *heard, int32_t first_of_nature);
static float loudness_of(const App *app);
static void keep_to_budget(App *app, HudSample sample);
static bool is_governed(const App *app);
static float budget_ms(const App *app);
static void save_for_what_begins(App *app);
static uint64_t rows_left_out(const App *app);

bool app_init(App *app) {
    use_baked_cell_size(&app->ui.settings);
    if (open_pictures(app) && open_input(app) && open_hud(app) && look_scene_init(&app->look) &&
        start_world(app)) {
        app->look.crew = crew_start(HANDS);
        hearing_init(&app->hearing, &app->scene.sim);
        house_sounds_init(&app->house_sounds, &app->scene.sim);
        nature_init(&app->nature, &app->scene.sim);
        sound_init(&app->sound, app->ui.settings.seed);
        run_take_up(app);
        return true;
    }
    app_free(app);
    return false;
}

static bool load_glyphs(Atlas *atlas, int32_t cell_w, int32_t cell_h) {
    char path[PATH_CHARS];
    atlas_path(cell_w, cell_h, path, sizeof path);
    return atlas_load(atlas, path);
}

/* the glyphs of the world's three grids and the grids */
static bool open_pictures(App *app) {
    const Settings *s = &app->ui.settings;
    return load_glyphs(&app->world_atlas, s->cell_w, s->cell_h) &&
           load_glyphs(&app->fine_atlas, s->cell_w / FINE_SCALE, s->cell_h / FINE_SCALE) &&
           load_glyphs(&app->hero_atlas, s->cell_w / HERO_SCALE, s->cell_h / HERO_SCALE) &&
           view_out_init(&app->out, s->fb_w / s->cell_w, s->fb_h / s->cell_h);
}

/* the keys, and the script that they are recorded to or played from */
static bool open_input(App *app) {
    const Args *a = &app->args;
    InputConfig keys = app->ui.settings.input;
    if (!a->debug) {
        input_config_drop_debug_keys(&keys);
    }
    app->input = input_create(&keys);
    if (!app->input) {
        return false;
    }
    bool scripted = a->record_path || a->play_path;
    if (scripted && !input_script_init(&app->script, SCRIPT_MAX_STEPS)) {
        return false;
    }
    if (a->play_path && !input_script_load(&app->script, a->play_path)) {
        return false;
    }
    /* a path that cannot be written must stop the game now, not cost a session at its end */
    if (a->record_path && !input_script_touch(a->record_path)) {
        return false;
    }
    if (a->play_path) {
        input_play_from(app->input, &app->script);
    } else if (a->record_path && !a->headless) {
        input_record_to(app->input, &app->script);
    }
    return true;
}

static bool open_hud(App *app) {
    const Settings *s = &app->ui.settings;
    bool small = s->fb_w < HUD_FULL_CELL_MIN_FB_W || s->fb_h < HUD_FULL_CELL_MIN_FB_H;
    int32_t hud_w = small ? HUD_CELL_W / 2 : HUD_CELL_W;
    int32_t hud_h = small ? HUD_CELL_H / 2 : HUD_CELL_H;
    hud_stats_init(&app->stats);
    return load_glyphs(&app->hud_atlas, hud_w, hud_h) &&
           grid_init(&app->hud, s->fb_w / hud_w, s->fb_h / hud_h);
}

/* the scene as the settings and the arguments want it */
static bool start_world(App *app) {
    const Args *a = &app->args;
    const Settings *s = &app->ui.settings;
    app->showcase = a->showcase;
    if (a->quality >= 0) {
        quality_hold(&app->look.quality, a->quality);
    }
    app->ui.no_slow_time = a->tricks_off & LOOK_BLOW;
    SceneConfig scene_config = { .def = a->scene,
                                 .sim = { .seed = s->seed, .rain_pct = s->rain_pct },
                                 .view = s->view,
                                 .cells_per_metre = s->cells_per_metre };
    if (!scene_init(&app->scene, &scene_config)) {
        return false;
    }
    sim_learn_moves(&app->scene.sim);
    if (a->debug) {
        app->scene.debug_layers |= DEBUG_LAYER_SWEEPS;
    }
    scene_set_look_ahead(&app->scene, s->look_ahead_pct);
    scene_set_camera_breath(&app->scene, s->camera_breath);
    sim_set_hero_pace(&app->scene.sim, s->hero_pace);
    app->scene.sim.flash.pace = s->flash;
    if (a->has_place && !go_to_wanted_place(app)) {
        fprintf(stderr, "main: the scene \"%s\" with seed %u has no such --place\n",
                app->scene.def->name, (unsigned)s->seed);
        return false;
    }
    if (a->start_day) { /* wins over the day and hour of the scene */
        scene_start_at(&app->scene, a->start_day, a->start_hour * CLOCK_HOUR_S);
    }
    if (a->has_rain) {
        scene_hold_rain(&app->scene, a->rain_mm_h);
    }
    if (a->has_wind) {
        wind_set_mean(&app->scene.sim.wind, a->wind_mps);
    }
    if (a->has_storm) {
        scene_hold_storm(&app->scene);
    }
    if (a->has_snow) {
        scene_hold_snow(&app->scene, a->snow_mm_h, a->snow_c);
    }
    return true;
}

/* Glyphs exist for a few cell sizes only; with any other one the game starts at the default. */
static void use_baked_cell_size(Settings *s) {
    if (atlas_is_baked(s->cell_w, s->cell_h) &&
        atlas_is_baked(s->cell_w / FINE_SCALE, s->cell_h / FINE_SCALE) &&
        atlas_is_baked(s->cell_w / HERO_SCALE, s->cell_h / HERO_SCALE)) {
        return;
    }
    Settings defaults;
    settings_defaults(&defaults);
    fprintf(stderr, "settings: no glyphs for %dx%d cells; using the default %dx%d\n", s->cell_w,
            s->cell_h, defaults.cell_w, defaults.cell_h);
    s->cell_w = defaults.cell_w;
    s->cell_h = defaults.cell_h;
}

static bool go_to_wanted_place(App *app) {
    const Args *a = &app->args;
    return a->is_at_fall ? scene_go_to_fall(&app->scene, a->off_place_m)
                         : scene_go_to(&app->scene, a->place, a->off_place_m);
}

void app_free(App *app) {
    scene_shutdown(&app->scene);
    crew_end(app->look.crew);
    look_scene_shutdown(&app->look);
    input_script_shutdown(&app->script);
    input_destroy(app->input);
    view_out_free(&app->out);
    grid_free(&app->hud);
    atlas_free(&app->hud_atlas);
    atlas_free(&app->world_atlas);
    atlas_free(&app->fine_atlas);
    atlas_free(&app->hero_atlas);
}

GlrFrame app_frame(const App *app) {
    GlrFrame f = { 0 };
    view_out_push_layers(
        &app->out, (ViewAtlases){ &app->world_atlas, &app->fine_atlas, &app->hero_atlas }, &f);
    glr_frame_push(&f, &app->hud, &app->hud_atlas, (Vec2){ 0, 0 }, true);
    f.layers[f.count - 1].dim_below = ui_world_dim(&app->ui);
    f.lit = true;
    f.grade = scene_grade(&app->scene, app->ui.settings.night);
    f.look = scene_is_world_view(&app->scene) ? &app->look : NULL;
    return f;
}

bool app_open_renderer(App *app, WindowMode mode) {
    const Settings *s = &app->ui.settings;
    PlatformConfig pc = { s->fb_w, s->fb_h, mode };
    GlrConfig gc = { s->fb_w, s->fb_h, mode == WINDOW_HIDDEN, s->detail };
    GlrFrame layout = app_frame(app);
    if (!platform_open(pc)) {
        return false;
    }
    if (!glr_init(platform_gl_proc, gc, &layout)) {
        platform_close();
        return false;
    }
    if (!glr_has_look()) {
        scene_give_up_world_view(&app->scene);
    }
    return true;
}

void app_run_steps(App *app, int32_t steps) {
    if (steps == 0) {
        return;
    }
    double t0 = platform_seconds();
    for (int32_t i = 0; i < steps; i++) {
        if (app->args.has_take) {
            app_step_take(app);
            continue;
        }
        scene_run_steps(&app->scene, app->input, 1);
        app_hear(app);
    }
    app->ms_step = (platform_seconds() - t0) * MS_PER_S / steps;
}

/* she is on her way, her clothes hang and the rain falls when the picture begins */
static void run_take_up(App *app) {
    if (!app->args.has_take) {
        return;
    }
    take_begin(&app->args.take, &app->take, &app->scene);
    const int32_t steps = (int32_t)(app->args.take.lead_s * SIM_HZ);
    static float unheard[2 * (SOUND_HZ / SIM_HZ)];
    for (int32_t i = 0; i < steps; i++) {
        app_step_take(app);
        sound_mix(&app->sound, unheard, SOUND_HZ / SIM_HZ); /* no card plays yet */
    }
}

void app_step_take(App *app) {
    const Take *take = &app->args.take;
    const float at_s = (float)app->take_steps++ * SIM_DT_S - take->lead_s;
    Input in;
    take_step(take, &app->take, &app->scene, at_s, &in);
    if (!take_leads_her(take)) { /* she does what the scene has her do */
        scene_script(&app->scene, &in);
    }
    scene_step(&app->scene, &in);
    take_hold_air(take, &app->scene.sim.atmosphere);
    app_hear(app);
}

void app_step_built_in_script(App *app) {
    double t0 = platform_seconds();
    Input in;
    scene_script(&app->scene, &in);
    if (app->args.record_path) {
        input_script_append(&app->script, &in);
    }
    scene_step(&app->scene, &in);
    app_hear(app);
    app->ms_step = (platform_seconds() - t0) * MS_PER_S;
}

static void app_hear(App *app) {
    const Vec3 microphone = microphone_at(app);
    /* the flat views do not show what the scene painted on its ground */
    const HearingFrom from = { &app->scene.sim, scene_screen_right(&app->scene),
                               scene_is_world_view(&app->scene) ? app->scene.def->paved_at : NULL,
                               app->args.has_take ? &microphone : NULL };
    hearing_step(&app->hearing, &from, &app->heard);
    app->heard.loudness = loudness_of(app);
    const int32_t first_of_nature = app->heard.strike_count;
    nature_hear(&app->nature, &from, &app->heard);
    if (app->args.has_take && app->args.take.is_dry) {
        leave_out_water(&app->heard, first_of_nature);
    }
    house_sounds_hear(&app->house_sounds, &from, &app->heard);
    sound_post(&app->sound, &app->heard); /* lost where nobody listens */
}

/* It listens where the camera looks: once she has gone past it, it stays behind with the picture. */
static Vec3 microphone_at(const App *app) {
    const OrbitTripod *camera = &app->scene.orbit.tripod;
    const Vec3 her = app->scene.sim.gait.body.joint[JOINT_HEAD];
    const Vec3 way = vec3_sub(her, camera->eye);
    const float ahead_m = vec3_dot(way, vec3_norm(vec3_sub(camera->to, camera->eye)));
    const float past = clampf((MICROPHONE_LEAVES_M - ahead_m) / MICROPHONE_LEAVES_M, 0, 2);
    const float to_her_m = fmaxf(vec3_len(way), MICROPHONE_OFF_HER_M);
    const float near = clampf(1 - MICROPHONE_OFF_HER_M / to_her_m, MICROPHONE_TO_HER,
                              MICROPHONE_TO_HER_MOST);
    return vec3_add(camera->eye, vec3_scale(way, lerpf(near, MICROPHONE_BEHIND, 0.5f * past)));
}

static void leave_out_water(SoundStep *heard, int32_t first_of_nature) {
    static const SoundBedKind WATER[] = { SOUND_BED_SEA,       SOUND_BED_BREAKER_1,
                                          SOUND_BED_BREAKER_2, SOUND_BED_RIVER_LOW,
                                          SOUND_BED_RIVER_HIGH, SOUND_BED_FALL_ROAR,
                                          SOUND_BED_FALL_HISS };
    for (size_t i = 0; i < sizeof WATER / sizeof WATER[0]; i++) {
        heard->bed[WATER[i]].pa = (SoundSides){ 0, 0 };
    }
    for (int32_t i = heard->strike_count - 1; i >= first_of_nature; i--) {
        if (heard->strikes[i].is_choir) { /* its drops */
            heard->strikes[i] = heard->strikes[--heard->strike_count];
        }
    }
}

/* squared: half of the way sounds about half as loud */
static float loudness_of(const App *app) {
    const Settings *s = &app->ui.settings;
    const float part = (float)s->volume_pct / 100;
    return s->sound && !app->is_hushed ? part * part : 0;
}

void app_hush(App *app) {
    app->heard.loudness = 0;
    app->heard.strike_count = 0;
    sound_post(&app->sound, &app->heard);
}

void app_draw(App *app, float alpha) {
    double t0 = platform_seconds();
    scene_draw(&app->scene, alpha, &app->out);
    if (scene_is_world_view(&app->scene)) {
        const Settings *s = &app->ui.settings;
        const LookFrom from = { &app->scene.sim,
                                &app->scene.orbit,
                                &app->scene.eye,
                                s->night,
                                alpha,
                                (float)s->fb_w / (float)s->fb_h,
                                app->scene.def->dress };
        const bool is_bareheaded = app->args.has_take && app->args.take.is_bareheaded;
        app->scene.sim.hero_has_hat = s->hat && !is_bareheaded; /* no step of the simulation reads it */
        app->look.leaves = app->scene.leaves;
        app->look.has_soft_lightning = s->soft_lightning;
        app->look.tricks_off = rows_left_out(app);
        save_for_what_begins(app);
        look_scene_collect(&app->look, &from);
        app->look.has_lens = s->depth_of_field;
        app->look.has_motion_blur = s->motion_blur;
        if (app->scene.def->moon_hangs.y != 0) {
            app->look.moon_hangs = app->scene.def->moon_hangs;
            app->look.moon_wide = app->scene.def->moon_wide;
        }
        look_blow_collect(&app->look, &app->scene.blow, &app->scene.sim, s->blow_dim);
        const LeafSight sight = { &app->look.to_screen, app->look.origin, (1 - alpha) * SIM_DT_S,
                                  lerpf(0.4f, 1, app->look.quality.of[QUALITY_SMALL]),
                                  look_swim_in_pond_m(&app->scene.sim, app->look.her) };
        leaves_show(app->scene.leaves, &sight);
    }
    app_draw_hud(app);
    menu_draw(&app->ui.menu, &app->ui.settings, &app->hud);
    app->ms_draw = (platform_seconds() - t0) * MS_PER_S;
}

/* the rows of look_tricks.h that are not in this picture */
static uint64_t rows_left_out(const App *app) {
    const Args *a = &app->args;
    /* the camera of a take stands where she is seen */
    const bool hides_her = a->has_take && !a->take.shows_through;
    return a->tricks_off | app->take.tricks_off | app->costs_off |
           showcase_left_out(&app->showcase) | (hides_her ? LOOK_THROUGH : 0);
}

void app_draw_hud(App *app) {
    HudInfo info = { .renderer = glr_renderer_short(),
                     .gl_version = glr_gl_version(),
                     .display_period_ms = (float)MS_PER_S / (float)platform_display_hz(),
                     .pace = debug_pace_name(&app->ui.pace) };
    if (app->ui.hud == HUD_FULL) {
        scene_panel_info(&app->scene, &info);
        if (app->args.debug) {
            scene_panel_keys(app->scene.def, &info);
        }
    }
    const bool is_shown = app->showcase.step > 0 && scene_is_world_view(&app->scene);
    /* with the pictures a second, for all effects are at their most */
    hud_draw(&app->hud, is_shown && app->ui.hud == HUD_OFF ? HUD_COMPACT : app->ui.hud, &app->stats,
             &info);
    if (is_shown) {
        showcase_draw(&app->showcase, &app->look, &app->hud);
    }
    if (app->scene.def->debug_layers & DEBUG_LAYER_WIND) {
        scene_panel_wind_line(&app->scene, &app->hud);
    }
    if (app->scene.map) {
        scene_panel_map(&app->scene, &app->out, &app->hud);
    }
    if (app->scene.def->debug_layers & DEBUG_LAYER_WEATHER) {
        scene_panel_weather_line(&app->scene, &app->hud);
    }
}

void app_submit(App *app) {
    double t0 = platform_seconds();
    GlrFrame frame = app_frame(app);
    glr_draw(&frame);
    app->ms_submit = (platform_seconds() - t0) * MS_PER_S;
}

void app_record_frame_stats(App *app) {
    double now = platform_seconds();
    float frame_ms = app->frame_start_s > 0 ? (float)((now - app->frame_start_s) * MS_PER_S) : 0;
    app->frame_start_s = now;
    HudSample sample = { frame_ms, (float)app->ms_step, (float)app->ms_draw, (float)app->ms_submit,
                         glr_gpu_ms() };
    hud_stats_record(&app->stats, sample);
    keep_to_budget(app, sample);
}

/* Card and processor work at the same time, so the slower of the two says how many pictures there
 * are. What the submit takes is left out: in a window it holds the wait for the card. Without a
 * window every picture is whole, unless a budget is asked for: the same run gives the same
 * pictures. */
static void keep_to_budget(App *app, HudSample sample) {
    const Args *a = &app->args;
    if (app->showcase.step > 0) { /* or a step would show less than it is */
        quality_hold(&app->look.quality, 1);
    } else if (a->quality >= 0) {
        quality_hold(&app->look.quality, a->quality);
    } else if (is_governed(app)) {
        quality_watch(&app->look.quality, fmaxf(sample.gpu_ms, sample.step_ms + sample.draw_ms),
                      budget_ms(app), sample.frame_ms / (float)MS_PER_S);
    }
}

static bool is_governed(const App *app) {
    const Args *a = &app->args;
    return app->showcase.step == 0 && a->quality < 0 && (a->budget_ms > 0 || !a->headless) &&
           glr_has_look();
}

static float budget_ms(const App *app) {
    const float asked_ms = app->args.budget_ms;
    return asked_ms > 0 ? asked_ms : (float)MS_PER_S / (float)platform_display_hz();
}

/* The simulation knows of a bolt before the card has drawn the first picture of it. */
static void save_for_what_begins(App *app) {
    const Sim *sim = &app->scene.sim;
    const Atmosphere *air = &sim->atmosphere;
    const DearThings was = app->dear;
    const DearThings now = { .strikes = sim->storm.count,
                             .has_called_rain = air->held_lag_s > 0 && air->rain_rate_mm_h > 0,
                             .has_grass_fire = sim->grass_fire.burning > 0,
                             .has_burning_wood = sim->wood.burning + sim->roof_fires.burning > 0,
                             .has_burning_cloth = look_hangings_burn(&app->look.hangings) };
    app->dear = now;
    const float more_ms = (now.strikes != was.strikes ? STRIKE_MS : 0) +
                          (now.has_called_rain && !was.has_called_rain ? CALLED_RAIN_MS : 0) +
                          (now.has_grass_fire && !was.has_grass_fire ? GRASS_FIRE_MS : 0) +
                          (now.has_burning_wood && !was.has_burning_wood ? BURNING_THINGS_MS : 0) +
                          (now.has_burning_cloth && !was.has_burning_cloth ? BURNING_THINGS_MS : 0);
    if (more_ms > 0 && is_governed(app)) {
        quality_expect(&app->look.quality, more_ms, budget_ms(app));
    }
}
