/* scene meadow: a wild meadow on level ground with one hill. Nothing blows yet: the keys push the
 * grass, to see it bend, swing back and come to rest. */
#include "grass_sow.h"
#include "scene_list.h"

#define HILL_HEIGHT_M 2.5f
#define HILL_RADIUS_M 9.0f
#define PLUCK_RAD (PI_F / 6) /* 30 degrees */
#define PRESS_RAD 1.1f       /* what a storm would do */

static const Vec2 HILL_CENTRE_M = { 64.0f, 64.0f };

static void setup(Sim *sim);
static void on_key(Sim *sim, int32_t key);

const SceneDef scene_meadow = {
    .name = "meadow",
    .summary = "grass: tall and short stretches, clumps, bare patches; keys 1 to 3 push it",
    .setup = setup,
    .places = { { "edge of the turf", { 48, 64 } },
                { "tall grass", { 42, 71 } },
                { "hill top", { 64, 64 } },
                { "short turf", { 56, 57 } } },
    .on_key = on_key,
    .key_names = { "pluck east", "press north-east", "let go" },
};

static void setup(Sim *sim) {
    terrain_add_hill(&sim->terrain, HILL_CENTRE_M, HILL_HEIGHT_M, HILL_RADIUS_M);
    grass_sow(&sim->grass, &sim->terrain);
}

static void on_key(Sim *sim, int32_t key) {
    if (key == 0) {
        grass_pluck(&sim->grass, (Vec2){ PLUCK_RAD, 0 });
    } else if (key == 1) {
        grass_set_target(&sim->grass, vec2_scale(vec2_norm((Vec2){ 1, 1 }), PRESS_RAD));
    } else if (key == 2) {
        grass_set_target(&sim->grass, (Vec2){ 0, 0 });
    }
}
