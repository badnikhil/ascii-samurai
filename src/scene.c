#include "scene.h"

#define MARKER_START_X_M 48.0f
#define MARKER_START_Y_M 64.0f
#define MARKER_RADIUS_M 0.3f
#define MARKER_HEIGHT_M 1.7f
#define LOOK_AHEAD_DEFAULT 0.1f
#define PROP_COUNT 3
#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f
#define SCRIPT_LEG_STEPS \
    (4 * SIM_HZ) /* the scripted marker turns every 4 s: east, north, west, south */
#define SCRIPT_JUMP_EVERY_STEPS 90

/* things to walk behind, placed from the marker's start: x east, y north, radius, height (m) */
static const struct {
    Vec2 offset;
    float radius_m, height_m;
} PROPS[PROP_COUNT] = {
    { { 2, 2 }, 0.15f, 2.0f },     /* a post to the north: hides her from the top-down camera */
    { { -2, -1.5f }, 0.5f, 0.5f }, /* a low block to the south: hides her shins in the side view */
    { { 4, -1.5f }, 0.15f, 2.0f }, /* a post to the south: a ghost in the side view */
};
static const float ZOOM_FACTOR[ZOOM_STEPS] = { 1.0f, 0.5f, 2.0f }; /* default, wide, close */
static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };
static const Vec2 SCRIPT_DIRECTION[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

static CameraShot shot_of(const Scene *s, float alpha, const Grid *world_grid);
static void apply_view_keys(Scene *s, const Input *in);

bool scene_init(Scene *s, const SimConfig *config, ViewKind view, float cells_per_metre) {
    s->show_ground_debug = false;
    s->ground_debug = (GroundDebug){ 0 };
    if (!sim_init(&s->sim, config)) {
        return false;
    }
    if (!ground_debug_init(&s->ground_debug, &s->sim.ground)) {
        sim_shutdown(&s->sim);
        return false;
    }
    terrain_add_hill(&s->sim.terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    Vec3 start = { MARKER_START_X_M, MARKER_START_Y_M, 0 };
    s->marker = world_add_entity(&s->sim.world, start, MARKER_RADIUS_M, MARKER_HEIGHT_M);
    for (int32_t i = 0; i < PROP_COUNT; i++) {
        Vec3 at = { start.x + PROPS[i].offset.x, start.y + PROPS[i].offset.y, 0 };
        world_add_entity(&s->sim.world, at, PROPS[i].radius_m, PROPS[i].height_m);
    }
    sim_set_hero(&s->sim, s->marker);
    s->camera.look_ahead = LOOK_AHEAD_DEFAULT;
    camera_init(&s->camera, start.z, view, cells_per_metre);
    s->base_cells_per_metre = cells_per_metre;
    s->view = view;
    s->zoom = 0;
    return true;
}

void scene_shutdown(Scene *s) {
    ground_debug_shutdown(&s->ground_debug);
    sim_shutdown(&s->sim);
}

void scene_step(Scene *s, const Input *in) {
    apply_view_keys(s, in);
    sim_step(&s->sim, in);
    const Entity *m = &s->sim.world.ents[s->marker];
    camera_step(&s->camera, s->view, &s->sim.terrain, m);
    /* also while it is hidden, so that showing the layer never shows a seam */
    ground_debug_stain(&s->ground_debug, (Vec2){ m->pos.x, m->pos.y });
    ground_debug_step(&s->ground_debug, clock_calendar_dt_s(sim_clock(&s->sim)));
}

void scene_set_display(Scene *s, ViewKind view, float cells_per_metre) {
    if (s->base_cells_per_metre != cells_per_metre) {
        s->zoom = 0;
        s->base_cells_per_metre = cells_per_metre;
        camera_cut_to(&s->camera, view, cells_per_metre);
    } else if (s->view != view) {
        camera_cut_to(&s->camera, view, s->camera.cells_per_metre);
    }
    s->view = view;
}

void scene_run_steps(Scene *s, InputState *input, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        Input in;
        input_take_step(input, SIM_DT_S, &in);
        scene_step(s, &in);
    }
}

void scene_draw(const Scene *s, float alpha, ViewOut *out) {
    CameraShot shot = shot_of(s, alpha, &out->world);
    Camera camera = camera_view(&s->camera, &shot);
    Camera after_zoom = camera_view_after_zoom(&s->camera, &shot);
    ViewScene scene = { &s->sim, &camera, alpha, shot.hero,
                        s->show_ground_debug ? &s->ground_debug : NULL };
    view_draw_gliding(s->view, &scene, &after_zoom, out);
}

Camera scene_camera(const Scene *s, float alpha, const Grid *world_grid) {
    CameraShot shot = shot_of(s, alpha, world_grid);
    return camera_view(&s->camera, &shot);
}

/* the grid has a spare column and row that are not on the screen */
static CameraShot shot_of(const Scene *s, float alpha, const Grid *world_grid) {
    return (CameraShot){ s->view, alpha, entity_at(&s->sim.world.ents[s->marker], alpha),
                         (float)(world_grid->cols - 1),
                         (float)(world_grid->rows - 1) * CELL_ASPECT };
}

void scene_script(Input *in, uint32_t step) {
    int32_t leg = (int32_t)(step / SCRIPT_LEG_STEPS) % 4;
    *in = input_neutral();
    in->move = SCRIPT_DIRECTION[leg];
    in->aim = SCRIPT_DIRECTION[leg];
    in->held[ACT_RUN] = (leg & 1) != 0;
    in->pressed[ACT_JUMP] = step % SCRIPT_JUMP_EVERY_STEPS == 0;
    in->held[ACT_JUMP] = in->pressed[ACT_JUMP];
}

static void apply_view_keys(Scene *s, const Input *in) {
    if (in->pressed[ACT_VIEW]) {
        s->view = (ViewKind)((s->view + 1) % VIEW_KIND_COUNT);
    }
    if (in->pressed[ACT_ZOOM]) {
        s->zoom = (s->zoom + 1) % ZOOM_STEPS;
        camera_glide_to_zoom(&s->camera, s->base_cells_per_metre * ZOOM_FACTOR[s->zoom]);
    }
}
