/* scene core: level checker ground with one hill, and three solid things to walk around near the
 * start. The default scene. */
#include "scene_list.h"

#define START_X_M 48.0f
#define START_Y_M 64.0f
#define PROP_COUNT 3
#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f
#define SCRIPT_LEG_STEPS \
    (4 * SIM_HZ) /* the scripted marker turns every 4 s: east, north, west, south */
#define SCRIPT_JUMP_EVERY_STEPS 90

/* solid things, placed from the start: x east, y north, radius, height (m) */
static const struct {
    Vec2 offset;
    float radius_m, height_m;
} PROPS[PROP_COUNT] = {
    { { 2, 2 }, 0.15f, 2.0f },     /* a post to the north: hides her from the top-down camera */
    { { -2, -1.5f }, 0.5f, 0.5f }, /* a low block to the south: hides her shins in the side view */
    { { 4, -1.5f }, 0.15f, 2.0f }, /* a post to the south: a ghost in the side view */
};
static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };
static const Vec2 SCRIPT_DIRECTION[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

static void setup(Sim *sim);

const SceneDef scene_core = {
    .name = "core",
    .summary = "level ground with one hill, three solid things to walk around",
    .setup = setup,
    .script = scene_core_walk,
    .places = { { "start", { START_X_M, START_Y_M } },
                { "hill top", { 64, 64 } },
                { "south-west edge", { 2, 2 } },
                { "north-east edge", { 125, 125 } } },
};

void scene_core_walk(Input *in, uint32_t step) {
    int32_t leg = (int32_t)(step / SCRIPT_LEG_STEPS) % 4;
    *in = input_neutral();
    in->move = SCRIPT_DIRECTION[leg];
    in->aim = SCRIPT_DIRECTION[leg];
    in->held[ACT_RUN] = (leg & 1) != 0;
    in->pressed[ACT_JUMP] = step % SCRIPT_JUMP_EVERY_STEPS == 0;
    in->held[ACT_JUMP] = in->pressed[ACT_JUMP];
}

static void setup(Sim *sim) {
    terrain_add_hill(&sim->terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    for (int32_t i = 0; i < PROP_COUNT; i++) {
        Vec3 foot = { START_X_M + PROPS[i].offset.x, START_Y_M + PROPS[i].offset.y, 0 };
        Shape shape = shape_post(foot, PROPS[i].radius_m, PROPS[i].height_m);
        colliders_add_prop(&sim->colliders, &shape, &SURFACE_WOOD);
    }
}
