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
                { "inside, by the fire", { 64 - 0.8f, 64 + 3.95f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
    .dress = lane_dress,
    .paved_at = scene_lane_paved_at,
};

static void setup(Sim *sim) {
    scene_lane_setup(sim);
    sim->hero_has_hat = true; /* she lays it down by the fire */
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
        { 5.7f, 6.25f, { -1, 0 }, false },
        { 6.25f, 7.2f, { 0, 1 }, false },
        { 7.2f, 8.4f, { 0.98f, 0.20f }, false },
        { 8.6f, 8.6f, { 0, 0 }, true },
        { 16.4f, 16.4f, { 0, 0 }, true },
        { 20.0f, 21.3f, { -0.99f, -0.12f }, false },
        { 21.3f, 22.5f, { 0, -1 }, false },
        { 22.7f, 22.7f, { 0, 0 }, true },
    };
    *in = input_neutral();
    for (size_t i = 0; i < sizeof DOES / sizeof DOES[0]; i++) {
        const uint32_t from = (uint32_t)(DOES[i].from_s * SIM_HZ),
                       to = (uint32_t)(DOES[i].to_s * SIM_HZ);
        in->pressed[ACT_INTERACT] |= DOES[i].interacts && step == from;
        in->move = step >= from && step < to ? vec2_rot(DOES[i].move, PI_F / 2 - LOOK_YAW_RAD) : in->move;
    }
}
