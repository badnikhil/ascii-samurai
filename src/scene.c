#include "scene.h"

#include <math.h>

#define MARKER_START_X_M 48.0f
#define MARKER_START_Y_M 64.0f
#define MARKER_RADIUS_M 0.3f
#define MARKER_HEIGHT_M 1.7f
#define WALK_MPS 3.0f
#define RUN_MPS 6.0f
#define SCRIPT_LEG_STEPS \
    (4 * SIM_HZ) /* the scripted marker turns every 4 s: east, north, west, south */
#define SCRIPT_JUMP_EVERY_STEPS 90
#define SCRIPT_THROW_EVERY_STEPS 100
#define THROW_HEIGHT_M 1.5f /* above the feet */
#define THROW_MPS 5.0f      /* forward and up alike: 45 degrees, plus the thrower's own speed */

static const float ZOOM_FACTOR[ZOOM_STEPS] = { 1.0f, 0.5f, 2.0f }; /* default, wide, close */
static const Vec2 SCRIPT_DIRECTION[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

static void throw_stone(Scene *s);

bool scene_init(Scene *s, uint32_t seed, ViewKind view, float cells_per_metre) {
    world_init(&s->world, seed);
    Vec3 start = { MARKER_START_X_M, MARKER_START_Y_M, 0 };
    s->marker = world_add_entity(&s->world, start, MARKER_RADIUS_M, MARKER_HEIGHT_M);
    Vec2 look_at = { MARKER_START_X_M, MARKER_START_Y_M };
    s->camera = (Camera){ look_at, look_at, cells_per_metre };
    s->base_cells_per_metre = cells_per_metre;
    s->view = view;
    s->zoom = 0;
    s->facing = SCRIPT_DIRECTION[0];
    return stones_init(&s->stones);
}

void scene_shutdown(Scene *s) {
    stones_shutdown(&s->stones);
}

void scene_apply_input(Scene *s, const Input *in) {
    Entity *m = &s->world.ents[s->marker];
    entity_set_walk(m, in->move, in->run ? RUN_MPS : WALK_MPS);
    if (in->pressed[ACT_PRIMARY]) {
        entity_jump(m);
    }
    if (in->move.x != 0 || in->move.y != 0) {
        s->facing = in->move;
    }
    if (in->pressed[ACT_SECONDARY]) {
        throw_stone(s);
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
    stones_step(&s->stones, &s->world, SIM_DT_S);
    const Entity *m = &s->world.ents[s->marker];
    camera_follow(&s->camera, (Vec2){ m->pos.x, m->pos.y }, SIM_DT_S);
}

void scene_draw(const Scene *s, float alpha, ViewOut *out) {
    ViewScene scene = { &s->world, &s->camera, alpha };
    view_draw(view_of(s->view), &scene, out);
}

void scene_script(Input *in, uint32_t step) {
    int32_t leg = (int32_t)(step / SCRIPT_LEG_STEPS) % 4;
    for (int32_t i = 0; i < ACT_COUNT; i++) {
        in->pressed[i] = false;
    }
    in->move = SCRIPT_DIRECTION[leg];
    in->run = (leg & 1) != 0;
    in->pressed[ACT_PRIMARY] = step % SCRIPT_JUMP_EVERY_STEPS == 0;
    in->pressed[ACT_SECONDARY] = step % SCRIPT_THROW_EVERY_STEPS == 0;
}

static void throw_stone(Scene *s) {
    const Entity *m = &s->world.ents[s->marker];
    Vec3 hand = { m->pos.x, m->pos.y, m->pos.z + THROW_HEIGHT_M };
    float per_length = THROW_MPS / sqrtf(s->facing.x * s->facing.x + s->facing.y * s->facing.y);
    Vec3 vel = { m->vel.x + s->facing.x * per_length, m->vel.y + s->facing.y * per_length,
                 m->vel.z + THROW_MPS };
    stones_throw(&s->stones, &s->world, hand, vel);
}
