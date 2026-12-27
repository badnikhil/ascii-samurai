/* scene firelane: the lane with its lanterns but without pine and knocker, and an iron bowl of fire beside
 * the stones. For takes that want lamps, fire, stone and mist in one picture. */
#include "fire_stand.h"
#include "lane_house.h"
#include "lane_set.h"
#include "scene_list.h"

#define BOWL_AT_M { 3.05f, 1.95f } /* from LANE_AT_M: past the corner of the house */
#define BOWL_UP_M 0.80f
#define BOWL_WIDE_M 0.24f
#define POSTS 6

/* their feet, metres from LANE_AT_M, and where the arm reaches */
static const struct {
    Vec2 foot;
    float arm_m;
} LANTERNS[POSTS] = {
    { { 14.5f, 3.35f }, -0.42f }, { { 10.6f, 0.95f }, 0.42f },  { { 6.9f, 2.95f }, -0.42f },
    { { 5.6f, -0.55f }, 0.42f },  { { 9.4f, -1.55f }, 0.42f }, { { 13.0f, -0.75f }, 0.42f },
};

static void setup(Sim *sim);
static void dress(LookSet *set);

const SceneDef scene_firelane = {
    .name = "firelane",
    .summary = "the lane with lanterns and a bowl of fire, without pine and knocker; for takes",
    .setup = setup,
    .places = { { "by the pond", LANE_AT_M } },
    .dress = dress,
};

static void setup(Sim *sim) {
    const Vec2 at = vec2_add((Vec2)LANE_AT_M, (Vec2)BOWL_AT_M);
    const float ground_m = terrain_height(&sim->terrain, at.x, at.y);
    scene_lane.setup(sim); /* the trunk of the pine and the knocker still stop who walks there: nobody does in a take */
    Fire *fire = fires_add(&sim->fires, (Vec3){ at.x, at.y, ground_m + BOWL_UP_M }, BOWL_WIDE_M);
    if (fire) {
        fire->up_m = BOWL_UP_M;
        fire->is_kept = true;
    }
    const Shape bowl = shape_post((Vec3){ at.x, at.y, ground_m }, BOWL_WIDE_M, BOWL_UP_M);
    colliders_add(&sim->colliders, &bowl, &SURFACE_STONE);
}

static void dress(LookSet *set) {
    const Vec2 at = BOWL_AT_M;
    lane_dress_house_and_garden(set);
    for (int32_t i = 0; i < POSTS; i++) {
        lane_lantern_on_post(set, LANTERNS[i].foot, LANTERNS[i].arm_m);
    }
    fire_stand_add(set, (Vec3){ at.x, at.y, BOWL_UP_M }, BOWL_WIDE_M, BOWL_UP_M);
}
