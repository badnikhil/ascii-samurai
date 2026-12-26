/* scene koi: the pond of the lane on a morning in June. She stands a step from the edge; run without
 * keys she kneels, waits until the fish are back, takes one and lets it go. */
#include "lane_set.h"
#include "scene_list.h"

#define JUNE_DAY 172
#define MORNING_S (7.6 * 3600)

static void setup(Sim *sim);
static void script(Input *in, uint32_t step);
static bool paved_at(Vec2 at_m, FootingKind *out_kind);
extern const SceneDef scene_lane;

const SceneDef scene_koi = {
    .name = "koi",
    .summary = "a pond in the morning: X kneels, the keys move her hand, E puts it in, let go: it "
               "closes",
    .setup = setup,
    .script = script,
    .places = { { "by the pond", { 63.6f, 64.75f } }, { "south shore", { 64.6f, 59.2f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
    .dress = lane_dress,
    .paved_at = paved_at,
};

static void setup(Sim *sim) {
    scene_lane.setup(sim);
    sim_set_calendar(sim, JUNE_DAY, MORNING_S);
}

static bool paved_at(Vec2 at_m, FootingKind *out_kind) {
    return scene_lane.paved_at(at_m, out_kind);
}

static void script(Input *in, uint32_t step) {
    const float s = (float)step / SIM_HZ;
    *in = input_neutral();
    in->pressed[ACT_SIT] = step == SIM_HZ;
    in->held[ACT_INTERACT] = s > 8 && s < 40;
}
