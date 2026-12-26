/* scene house: at the door of the house of the lane, at dusk in the rain, to go in and sit down by
 * the fire. A headless run does all of it by itself. */
#include "scene_lane.h"
#include "scene_list.h"

#define DUSK_DAY 172
#define DUSK_S (19.45 * 3600)
#define RAIN_MM_H 5.0f

static void setup(Sim *sim);
static void go_in_and_out(Input *in, uint32_t step);

const SceneDef scene_house = {
    .name = "house",
    .summary = "at the door of a house at dusk in the rain: E opens it, and by the fire E sits "
               "down; best with --view world",
    .setup = setup,
    .script = go_in_and_out,
    .places = { { "before the door", { 64 - 2.0f, 64 + 0.55f } },
                { "inside, by the fire", { 64 - 1.0f, 64 + 4.0f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
    .dress = lane_dress,
    .paved_at = scene_lane_paved_at,
};

static void setup(Sim *sim) {
    scene_lane_setup(sim);
    sim_set_calendar(sim, DUSK_DAY, DUSK_S);
    sim_hold_rain(sim, RAIN_MM_H);
}

/* walks up, opens, goes in to the fire, sits, rises, leaves, and shuts the door behind her. `move`
 * is over the ground; keys go by the camera of the world view, which turns them */
static void go_in_and_out(Input *in, uint32_t step) {
    static const struct {
        float from_s, to_s;
        Vec2 move;
        bool interacts; /* at from_s */
    } DOES[] = {
        { 0.5f, 1.9f, { 0, 1 }, false },
        { 2.2f, 2.2f, { 0, 0 }, true },
        { 5.6f, 6.6f, { 0, 1 }, false },
        { 6.6f, 7.5f, { 0.45f, 0.89f }, false },
        { 8.0f, 8.0f, { 0, 0 }, true },
        { 16.6f, 16.6f, { 0, 0 }, true },
        { 19.6f, 20.7f, { -0.35f, -0.93f }, false },
        { 20.7f, 21.7f, { 0, -1 }, false },
        { 22.0f, 22.0f, { 0, 0 }, true },
    };
    *in = input_neutral();
    for (size_t i = 0; i < sizeof DOES / sizeof DOES[0]; i++) {
        const uint32_t from = (uint32_t)(DOES[i].from_s * SIM_HZ),
                       to = (uint32_t)(DOES[i].to_s * SIM_HZ);
        in->pressed[ACT_INTERACT] |= DOES[i].interacts && step == from;
        in->move = step >= from && step < to ? vec2_rot(DOES[i].move, PI_F / 2 - LOOK_YAW_RAD) : in->move;
    }
}
