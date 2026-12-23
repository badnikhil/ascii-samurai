#include "scene.h"

#define MARKER_START_X_M 48.0f
#define MARKER_START_Y_M 64.0f
#define MARKER_RADIUS_M 0.3f
#define MARKER_HEIGHT_M 1.7f
#define PROP_COUNT 3
#define HELD_WINDS 4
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
/* what the wind speed key holds, one after the other: light air, breeze, strong breeze, gale */
static const float HELD_WIND_MPS[HELD_WINDS] = { 2, 6, 11, 17 };
static const Vec2 EAST = { 1, 0 }; /* where a dead calm starts to blow */
static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };
static const Vec2 SCRIPT_DIRECTION[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

static void apply_view_keys(Scene *s, const Input *in);
static void hold_next_wind_speed(WindField *wind);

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
    s->camera = (Camera){ start, start, cells_per_metre };
    s->base_cells_per_metre = cells_per_metre;
    s->eye = eye_used_to(sim_sky(&s->sim));
    s->view = view;
    s->zoom = 0;
    s->debug_layers = 0;
    return true;
}

void scene_shutdown(Scene *s) {
    ground_debug_shutdown(&s->ground_debug);
    sim_shutdown(&s->sim);
}

void scene_step(Scene *s, const Input *in) {
    apply_view_keys(s, in);
    if (in->pressed[ACT_DEBUG_WIND_SPEED]) {
        hold_next_wind_speed(&s->sim.wind);
    }
    sim_step(&s->sim, in);
    const Entity *m = &s->sim.world.ents[s->marker];
    float ground_m = terrain_height(&s->sim.terrain, m->pos.x, m->pos.y);
    camera_follow(&s->camera, (Vec3){ m->pos.x, m->pos.y, ground_m }, SIM_DT_S);
    eye_step(&s->eye, sim_sky(&s->sim), SIM_DT_S);
    /* also while it is hidden, so that showing the layer never shows a seam */
    ground_debug_stain(&s->ground_debug, (Vec2){ m->pos.x, m->pos.y });
    ground_debug_step(&s->ground_debug, clock_calendar_dt_s(sim_clock(&s->sim)));
}

void scene_set_display(Scene *s, ViewKind view, float cells_per_metre) {
    s->view = view;
    if (s->camera.cells_per_metre != cells_per_metre) {
        s->zoom = 0;
        s->base_cells_per_metre = cells_per_metre;
        s->camera.cells_per_metre = cells_per_metre;
    }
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
    return eye_grade(&s->eye, sim_sky(&s->sim), night, s->view);
}

void scene_draw(const Scene *s, float alpha, ViewOut *out) {
    Vec3 focus = entity_at(&s->sim.world.ents[s->marker], alpha);
    ViewScene scene = {
        &s->sim,        &s->camera, alpha, focus, s->show_ground_debug ? &s->ground_debug : NULL,
        s->debug_layers
    };
    view_draw(s->view, &scene, out);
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
    if (in->pressed[ACT_DEBUG_WIND]) {
        s->debug_layers ^= DEBUG_LAYER_WIND;
    }
    if (in->pressed[ACT_VIEW]) {
        s->view = (ViewKind)((s->view + 1) % VIEW_KIND_COUNT);
    }
    if (in->pressed[ACT_ZOOM]) {
        s->zoom = (s->zoom + 1) % ZOOM_STEPS;
        s->camera.cells_per_metre = s->base_cells_per_metre * ZOOM_FACTOR[s->zoom];
    }
}

/* the next stronger one in the direction it blows now; after the strongest it changes by itself
 * again */
static void hold_next_wind_speed(WindField *wind) {
    float mean_mps = vec2_len(wind->mean_mps), held_mps = wind->mean_is_held ? mean_mps : 0;
    Vec2 heading = mean_mps > 0 ? vec2_norm(wind->mean_mps) : EAST;
    for (int32_t i = 0; i < HELD_WINDS; i++) {
        if (HELD_WIND_MPS[i] > held_mps + 0.5f) { /* the length of a held one is rounded */
            wind_set_mean(wind, vec2_scale(heading, HELD_WIND_MPS[i]));
            return;
        }
    }
    wind_follow_weather(wind);
}
