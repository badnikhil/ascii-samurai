/* scene cloth: the house of the lane towards evening in a gusty wind, and before it the curtain at
 * its door, a row of banners, washing and the side of a tent.
 * She goes in through the curtain and comes out again. */
#include "colliders.h"
#include "lane_set.h"
#include "scene_lane.h"
#include "scene_list.h"

#define SUMMER_DAY 200
#define EVENING_S (17.4 * 3600)
#define GUSTY_MPS { 5.0f, 2.0f }
#define SCREEN_TURN_RAD (PI_F / 2 - LOOK_YAW_RAD) /* the keys go by the picture */
#define STEPS_AROUND (18 * SIM_HZ)

static void setup(Sim *sim);
static void go_in_and_out(Input *in, uint32_t step);
static void dress(LookSet *set);

/* before the door */
const SceneDef scene_cloth = {
    .name = "cloth",
    .summary = "a door curtain, banners, washing and a tent in gusty wind; she walks through",
    .setup = setup,
    .script = go_in_and_out,
    .places = { { "before the curtain", { 61.55f, 63.2f } } },
    .on_key = scene_wind_key,
    .key_names = SCENE_WIND_KEY_NAMES,
    .dress = dress,
    .paved_at = scene_lane_paved_at,
};

/* metres from LANE_AT_M; the lane's own curtain is in lane_set.c */
static const Hanging HUNG[] = {
    { .kind = HANGING_BANNER, .at = { -5.4f, 0.6f, 0 }, .tall_m = 3.3f, .open = 1, .seed = 2 },
    { .kind = HANGING_BANNER, .at = { -7.4f, -1.9f, 0 }, .tall_m = 4.2f, .open = 1, .seed = 3 },
    { .kind = HANGING_BANNER, .at = { -9.4f, -4.4f, 0 }, .tall_m = 4.2f, .open = 1, .seed = 4 },
    { .kind = HANGING_WASHING,
      .at = { 6.6f, 2.6f, 1.95f },
      .turn_rad = -0.4f,
      .half_m = 1.55f,
      .tall_m = 1.95f,
      .open = 1,
      .seed = 5 },
    { .kind = HANGING_TENT,
      .at = { -10.2f, 1.6f, 2.0f },
      .turn_rad = 0.5f,
      .half_m = 1.95f,
      .tall_m = 2.0f,
      .open = 1,
      .seed = 6 },
};
#define HUNG_COUNT ((int32_t)(sizeof HUNG / sizeof HUNG[0]))

static void setup(Sim *sim) {
    extern const SceneDef scene_lane;
    scene_lane.setup(sim);
    for (int32_t i = 0; i < HUNG_COUNT; i++) {
        const Vec2 middle = LANE_AT_M;
        Vec2 feet[2];
        const int32_t count = hanging_feet(&HUNG[i], feet);
        for (int32_t k = 0; k < count; k++) {
            const Vec2 at = vec2_add(middle, feet[k]);
            const Vec3 foot = { at.x, at.y, terrain_height(&sim->terrain, at.x, at.y) };
            const Shape post = shape_post(foot, HANGING_POST_M, HUNG[i].tall_m);
            colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
        }
    }
    wind_set_mean(&sim->wind, (Vec2)GUSTY_MPS);
    sim_set_calendar(sim, SUMMER_DAY, EVENING_S);
}

static void dress(LookSet *set) {
    lane_dress(set);
    for (int32_t i = 0; i < HUNG_COUNT; i++) {
        set->hanging[set->hanging_count++] = HUNG[i];
    }
}

/* she waits, goes in, looks round, comes out and waits */
static void go_in_and_out(Input *in, uint32_t step) {
    const float at_s = (float)(step % STEPS_AROUND) / SIM_HZ;
    const float ahead = at_s > 2.0f && at_s < 5.9f ? 1 : at_s > 8.0f && at_s < 11.9f ? -1 : 0;
    if (ahead != 0) {
        in->move = in->aim = vec2_rot((Vec2){ 0, ahead }, SCREEN_TURN_RAD);
    }
}
