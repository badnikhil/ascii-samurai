#include "scene.h"

#define MARKER_START_X_M 48.0f
#define MARKER_START_Y_M 64.0f
#define MARKER_RADIUS_M 0.3f
#define MARKER_HEIGHT_M 1.7f
#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f
#define SCRIPT_LEG_STEPS \
    (4 * SIM_HZ) /* the scripted marker turns every 4 s: east, north, west, south */
#define SCRIPT_JUMP_EVERY_STEPS 90

static const float ZOOM_FACTOR[ZOOM_STEPS] = { 1.0f, 0.5f, 2.0f }; /* default, wide, close */
static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };
static const Vec2 SCRIPT_DIRECTION[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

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
    sim_set_hero(&s->sim, s->marker);
    Vec2 look_at = { MARKER_START_X_M, MARKER_START_Y_M };
    s->camera = (Camera){ look_at, look_at, cells_per_metre };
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
    const Vec2 feet = { m->pos.x, m->pos.y };
    /* also while it is hidden, so that showing the layer never shows a seam */
    ground_debug_stain(&s->ground_debug, feet);
    ground_debug_step(&s->ground_debug, clock_calendar_dt_s(sim_clock(&s->sim)));
    camera_follow(&s->camera, feet, SIM_DT_S);
}

void scene_run_steps(Scene *s, InputState *input, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        Input in;
        input_take_step(input, SIM_DT_S, &in);
        scene_step(s, &in);
    }
}

void scene_draw(const Scene *s, float alpha, ViewOut *out) {
    ViewScene scene = { &s->sim.world, &s->camera, alpha,
                        s->show_ground_debug ? &s->ground_debug : NULL };
    view_draw(view_of(s->view), &scene, out);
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
        s->camera.cells_per_metre = s->base_cells_per_metre * ZOOM_FACTOR[s->zoom];
    }
}
