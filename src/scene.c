#include "scene.h"

#define MARKER_START_X_M 48.0f
#define MARKER_START_Y_M 64.0f
#define MARKER_RADIUS_M 0.3f
#define MARKER_HEIGHT_M 1.7f
#define WALK_MPS 3.0f
#define RUN_MPS 6.0f
#define SCRIPT_LEG_STEPS \
    (4 * SIM_HZ) /* the scripted marker turns every 4 s: east, north, west, south */
#define SCRIPT_JUMP_EVERY_STEPS 90

static const float ZOOM_FACTOR[ZOOM_STEPS] = { 1.0f, 0.5f, 2.0f }; /* default, wide, close */
static const Vec2 SCRIPT_DIRECTION[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

void scene_init(Scene *s, uint32_t seed, ViewKind view, float cells_per_metre) {
    world_init(&s->world, seed);
    Vec3 start = { MARKER_START_X_M, MARKER_START_Y_M, 0 };
    s->marker = world_add_entity(&s->world, start, MARKER_RADIUS_M, MARKER_HEIGHT_M);
    Vec2 look_at = { MARKER_START_X_M, MARKER_START_Y_M };
    s->camera = (Camera){ look_at, look_at, cells_per_metre };
    s->base_cells_per_metre = cells_per_metre;
    s->view = view;
    s->zoom = 0;
    s->ground_debug = NULL;
}

void scene_apply_input(Scene *s, const Input *in) {
    Entity *m = &s->world.ents[s->marker];
    entity_set_walk(m, in->move, in->held[ACT_RUN] ? RUN_MPS : WALK_MPS);
    if (in->pressed[ACT_JUMP]) {
        entity_jump(m);
    }
    if (in->pressed[ACT_VIEW]) {
        s->view = (ViewKind)((s->view + 1) % VIEW_KIND_COUNT);
    }
    if (in->pressed[ACT_ZOOM]) {
        s->zoom = (s->zoom + 1) % ZOOM_STEPS;
        s->camera.cells_per_metre = s->base_cells_per_metre * ZOOM_FACTOR[s->zoom];
    }
}

void scene_step(Scene *s) {
    world_step(&s->world, SIM_DT_S);
    const Entity *m = &s->world.ents[s->marker];
    camera_follow(&s->camera, (Vec2){ m->pos.x, m->pos.y }, SIM_DT_S);
}

void scene_run_steps(Scene *s, InputState *input, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        Input in;
        input_take_step(input, SIM_DT_S, &in);
        scene_apply_input(s, &in);
        scene_step(s);
    }
}

void scene_draw(const Scene *s, float alpha, ViewOut *out) {
    ViewScene scene = { &s->world, &s->camera, alpha, s->ground_debug };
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
