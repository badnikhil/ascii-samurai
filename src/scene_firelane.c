/* scene firelane: the lane with the lanterns, and an iron bowl of fire beside its stones. For takes
 * that want lamps, fire, wet stone and mist in one picture. */
#include "fire_stand.h"
#include "lane_set.h"
#include "scene_list.h"

#define BOWL_AT_M { 3.05f, 1.95f } /* from LANE_AT_M: past the corner of the house */
#define BOWL_UP_M 0.80f
#define BOWL_WIDE_M 0.24f

static void setup(Sim *sim);
static void dress(LookSet *set);

const SceneDef scene_firelane = {
    .name = "firelane",
    .summary = "the lane with the lanterns and a bowl of fire; for takes",
    .setup = setup,
    .places = { { "by the pond", LANE_AT_M } },
    .dress = dress,
};

static void setup(Sim *sim) {
    const Vec2 at = vec2_add((Vec2)LANE_AT_M, (Vec2)BOWL_AT_M);
    const float ground_m = terrain_height(&sim->terrain, at.x, at.y);
    scene_lanterns.setup(sim);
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
    scene_lanterns.dress(set);
    fire_stand_add(set, (Vec3){ at.x, at.y, BOWL_UP_M }, BOWL_WIDE_M, BOWL_UP_M);
}
