/* scene lanterns: the corner of the lane, and the way that leads to it out of the dark, with
 * lanterns of paper on posts beside it. For takes: somebody goes from lantern to lantern. */
#include <math.h>

#include "lane_house.h"
#include "lane_set.h"
#include "look_lamps.h"
#include "scene_list.h"
#include "set_build.h"

#define POSTS 4
#define POST_HALF_M 0.05f
#define POST_UP_M 2.35f
#define ARM_M 0.42f       /* it carries the lantern so far out over the way */
#define LANTERN_UP_M 1.78f /* its middle: over her head's height at the way's edge */

/* their feet, metres from LANE_AT_M; the arm reaches south above 0, north below */
static const struct {
    Vec2 foot;
    float arm_m;
} LANTERNS[POSTS] = {
    { { 14.5f, 3.35f }, -ARM_M },
    { { 10.6f, 0.95f }, ARM_M },
    { { 6.9f, 2.95f }, -ARM_M },
    { { -5.9f, 0.57f }, -ARM_M },
};

static void setup(Sim *sim);
static void dress(LookSet *set);

const SceneDef scene_lanterns = {
    .name = "lanterns",
    .summary = "the lane with a way out of the dark, a lantern every few steps; for takes",
    .setup = setup,
    .places = { { "by the pond", LANE_AT_M } },
    .dress = dress,
};

static void setup(Sim *sim) {
    const Vec2 at = LANE_AT_M;
    scene_lane.setup(sim);
    for (int32_t i = 0; i < POSTS; i++) {
        const Vec2 foot = vec2_add(at, LANTERNS[i].foot);
        const Shape post = shape_post((Vec3){ foot.x, foot.y, terrain_height(&sim->terrain, foot.x, foot.y) },
                                      POST_HALF_M, POST_UP_M);
        colliders_add(&sim->colliders, &post, &SURFACE_WOOD);
    }
}

static void dress(LookSet *set) {
    lane_dress(set);
    for (int32_t i = 0; i < POSTS; i++) {
        lane_lantern_on_post(set, LANTERNS[i].foot, LANTERNS[i].arm_m);
    }
}

void lane_lantern_on_post(LookSet *set, Vec2 foot, float arm_m) {
    static const SetWeave TIMBER = { "|lH|", SET_WOOD, { 0.060f, 0.110f }, 1.2f, 0.15f };
    static const SetWeave BEAM = { "==-=", SET_WOOD, { 0.070f, 0.080f }, 1.2f, 0.15f };
    const float end = foot.y + arm_m, half = POST_HALF_M;
    const float south = fminf(foot.y, end) - half, north = fmaxf(foot.y, end) + half;
    set_box(set, (Vec3){ foot.x - half, foot.y - half, 0 },
            (Vec3){ foot.x + half, foot.y + half, POST_UP_M }, &TIMBER, &TIMBER);
    set_box(set, (Vec3){ foot.x - 0.03f, south, POST_UP_M - 0.10f },
            (Vec3){ foot.x + 0.03f, north, POST_UP_M - 0.03f }, &BEAM, &BEAM);
    lane_hang_lantern(set, (Vec3){ foot.x, end, LANTERN_UP_M }, POST_UP_M - 0.10f);
}
