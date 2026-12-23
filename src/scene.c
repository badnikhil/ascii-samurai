#include "scene.h"

#define MARKER_RADIUS_M 0.3f
#define MARKER_HEIGHT_M 1.7f
#define TIME_SCALE_COUNT 3

static const float ZOOM_FACTOR[ZOOM_STEPS] = { 1.0f, 0.5f, 2.0f }; /* default, wide, close */
/* what the time scale key cycles through: real time, the default, a game day in 2.4 minutes */
static const float TIME_SCALES[TIME_SCALE_COUNT] = { 1.0f, CLOCK_TIME_SCALE_DEFAULT, 600.0f };

static CameraShot shot_of(const Scene *s, float alpha, const Grid *world_grid);
static Camera map_camera(const Terrain *t, int32_t screen_rows);
static void go_to_place(Scene *s, int32_t place);
static void apply_view_keys(Scene *s, const Input *in);
static void apply_debug_keys(Scene *s, const Input *in);
static void apply_clock_keys(Scene *s, const Input *in);
static float next_time_scale(float time_scale);

bool scene_init(Scene *s, const SceneConfig *config) {
    s->show_ground_debug = false;
    s->ground_debug = (GroundDebug){ 0 };
    s->def = config->def ? config->def : scene_at(0);
    SimConfig sim_config = config->sim;
    sim_config.ground = s->def->ground;
    if (!sim_init(&s->sim, &sim_config)) {
        return false;
    }
    if (!ground_debug_init(&s->ground_debug, &s->sim.ground)) {
        sim_shutdown(&s->sim);
        return false;
    }
    s->marker = world_add_entity(&s->sim.world, (Vec3){ 0 }, MARKER_RADIUS_M, MARKER_HEIGHT_M);
    sim_set_hero(&s->sim, s->marker);
    s->def->setup(&s->sim);
    s->camera = (CameraRig){ .cells_per_metre = config->cells_per_metre };
    s->base_cells_per_metre = config->cells_per_metre;
    s->view = config->view;
    s->eye = eye_used_to(sim_sky(&s->sim));
    s->zoom = 0;
    s->map = false;
    go_to_place(s, 0);
    return true;
}

void scene_shutdown(Scene *s) {
    ground_debug_shutdown(&s->ground_debug);
    sim_shutdown(&s->sim);
}

void scene_step(Scene *s, const Input *in) {
    apply_view_keys(s, in);
    apply_debug_keys(s, in);
    sim_step(&s->sim, in);
    const Entity *m = &s->sim.world.ents[s->marker];
    camera_step(&s->camera, s->view, &s->sim.terrain, m);
    eye_step(&s->eye, sim_sky(&s->sim), SIM_DT_S);
    /* also while it is hidden, so that showing the layer never shows a seam */
    ground_debug_stain(&s->ground_debug, (Vec2){ m->pos.x, m->pos.y });
    ground_debug_step(&s->ground_debug, clock_calendar_dt_s(sim_clock(&s->sim)));
}

void scene_set_display(Scene *s, ViewKind view, float cells_per_metre) {
    if (s->camera.cells_per_metre != cells_per_metre) {
        s->zoom = 0;
        s->base_cells_per_metre = cells_per_metre;
        camera_cut_to(&s->camera, view, cells_per_metre);
    } else if (s->view != view) {
        camera_cut_to(&s->camera, view, s->camera.cells_per_metre);
    }
    s->view = view;
}

void scene_set_look_ahead(Scene *s, int32_t percent_of_screen) {
    s->camera.look_ahead = (float)percent_of_screen / 100;
}

void scene_run_steps(Scene *s, InputState *input, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        Input in;
        input_take_step(input, SIM_DT_S, &in);
        scene_step(s, &in);
    }
}

void scene_start_at(Scene *s, int32_t day_of_year, double day_s) {
    sim_set_calendar(&s->sim, day_of_year, day_s);
    s->eye = eye_used_to(sim_sky(&s->sim));
}

GlrGrade scene_grade(const Scene *s, NightMode night) {
    return eye_grade(&s->eye, sim_sky(&s->sim), night, s->map ? VIEW_TOPDOWN : s->view);
}

void scene_draw(const Scene *s, float alpha, ViewOut *out) {
    CameraShot shot = shot_of(s, alpha, &out->world);
    Camera camera = camera_view(&s->camera, &shot);
    Camera after_zoom = camera_view_after_zoom(&s->camera, &shot);
    if (s->map) {
        camera = after_zoom = map_camera(&s->sim.terrain, out->world.rows);
    }
    ViewScene scene = { .sim = &s->sim,
                        .camera = &camera,
                        .alpha = alpha,
                        .focus = shot.hero,
                        .ground_debug = s->show_ground_debug && !s->map ? &s->ground_debug : NULL,
                        .debug_layers = s->map ? 0 : s->def->debug_layers };
    view_draw_gliding(s->map ? VIEW_TOPDOWN : s->view, &scene, &after_zoom, out);
}

/* the grid has a spare column and row that are not on the screen */
static CameraShot shot_of(const Scene *s, float alpha, const Grid *world_grid) {
    return (CameraShot){ s->view, alpha, entity_at(&s->sim.world.ents[s->marker], alpha),
                         (float)(world_grid->cols - 1),
                         (float)(world_grid->rows - 1) * CELL_ASPECT };
}

/* over the middle of the ground, so far out that its whole north-south length fits */
static Camera map_camera(const Terrain *t, int32_t screen_rows) {
    Vec3 middle = { t->last_x_m / 2, t->last_y_m / 2, 0 };
    return (Camera){ middle, middle, (float)(screen_rows * CELL_ASPECT) / t->last_y_m };
}

void scene_script(const Scene *s, Input *in) {
    *in = input_neutral();
    if (s->def->script) {
        s->def->script(in, sim_step_count(&s->sim));
    }
}

/* the camera jumps along, instead of travelling there */
static void go_to_place(Scene *s, int32_t place) {
    sim_place_hero(&s->sim, s->def->places[place].at_m);
    camera_come_to_rest(&s->camera, s->view, s->sim.world.ents[s->marker].pos.z);
}

static void apply_view_keys(Scene *s, const Input *in) {
    if (in->pressed[ACT_VIEW]) {
        s->view = (ViewKind)((s->view + 1) % VIEW_KIND_COUNT);
    }
    if (in->pressed[ACT_MAP]) {
        s->map = !s->map;
    }
    if (in->pressed[ACT_ZOOM]) {
        s->zoom = (s->zoom + 1) % ZOOM_STEPS;
        camera_glide_to_zoom(&s->camera, s->base_cells_per_metre * ZOOM_FACTOR[s->zoom]);
    }
}

/* The debug keys that change the world. They come with a step's Input like any other key, so a
 * recorded run replays them. Without --debug no key is bound to them. */
static void apply_debug_keys(Scene *s, const Input *in) {
    apply_clock_keys(s, in);
    for (int32_t place = 0; place < SCENE_PLACES; place++) {
        if (in->pressed[ACT_DEBUG_PLACE_1 + place] && s->def->places[place].name) {
            go_to_place(s, place);
        }
    }
    for (int32_t key = 0; key < SCENE_KEYS; key++) {
        if (in->pressed[ACT_DEBUG_SCENE_1 + key] && s->def->key_names[key]) {
            s->def->on_key(&s->sim, key);
        }
    }
}

static void apply_clock_keys(Scene *s, const Input *in) {
    SimClock *clock = &s->sim.clock;
    int32_t hours = in->pressed[ACT_DEBUG_HOUR_FORWARD] - in->pressed[ACT_DEBUG_HOUR_BACK];
    int32_t days = in->pressed[ACT_DEBUG_DAY_FORWARD] - in->pressed[ACT_DEBUG_DAY_BACK];
    if (hours != 0 || days != 0) {
        scene_start_at(s, clock->day_of_year + days, clock->day_s + hours * CLOCK_HOUR_S);
    }
    if (in->pressed[ACT_DEBUG_TIME_SCALE]) {
        clock_set_time_scale(clock, next_time_scale(clock->time_scale));
    }
}

/* the next faster one, from the fastest back to the slowest */
static float next_time_scale(float time_scale) {
    for (int32_t i = 0; i < TIME_SCALE_COUNT; i++) {
        if (TIME_SCALES[i] > time_scale) {
            return TIME_SCALES[i];
        }
    }
    return TIME_SCALES[0];
}
