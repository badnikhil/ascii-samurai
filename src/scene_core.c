/* scene core: level checker ground with one hill, and nothing else. The default scene. */
#include "scene_list.h"

#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f
#define SCRIPT_LEG_STEPS \
    (4 * SIM_HZ) /* the scripted marker turns every 4 s: east, north, west, south */
#define SCRIPT_JUMP_EVERY_STEPS 90

static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };
static const Vec2 SCRIPT_DIRECTION[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

static void setup(Sim *sim);
static void script(Input *in, uint32_t step);

const SceneDef scene_core = {
    .name = "core",
    .summary = "level ground with one hill",
    .setup = setup,
    .script = script,
    .places = { { "start", { 48, 64 } },
                { "hill top", { 64, 64 } },
                { "south-west edge", { 2, 2 } },
                { "north-east edge", { 125, 125 } } },
};

static void setup(Sim *sim) {
    terrain_add_hill(&sim->terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
}

static void script(Input *in, uint32_t step) {
    int32_t leg = (int32_t)(step / SCRIPT_LEG_STEPS) % 4;
    *in = input_neutral();
    in->move = SCRIPT_DIRECTION[leg];
    in->aim = SCRIPT_DIRECTION[leg];
    in->held[ACT_RUN] = (leg & 1) != 0;
    in->pressed[ACT_JUMP] = step % SCRIPT_JUMP_EVERY_STEPS == 0;
    in->held[ACT_JUMP] = in->pressed[ACT_JUMP];
}
