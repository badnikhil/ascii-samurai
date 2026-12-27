#include "lane_set.h"

#include "lane_garden.h"
#include "lane_house.h"
#include "lane_pine.h"
#include "look_knocker.h"

const Vec4 LANE_STONES[LANE_FLAGS] = {
    { -8.05f, -0.95f, 0.62f, 0.48f }, { -6.70f, -0.72f, 0.60f, 0.50f },
    { -5.35f, -0.48f, 0.64f, 0.47f }, { -4.02f, -0.12f, 0.58f, 0.50f },
    { -2.72f, 0.28f, 0.62f, 0.48f },  { -1.40f, 0.62f, 0.60f, 0.50f },
    { -0.05f, 0.85f, 0.64f, 0.46f },  { 1.30f, 1.08f, 0.58f, 0.48f },
    { 2.55f, 1.62f, 0.60f, 0.48f },
};
const Vec3 LANE_PINE_M = { 4.7f, 0.3f, 0 }, LANE_LANTERN_M = { 2.55f, 0.15f, 0 };

/* before the open door, behind the posts of the veranda; its middle slit is where she goes in */
static const Hanging LANE_CURTAIN = { .kind = HANGING_CURTAIN,
                                      .at = { -2.0f, LANE_POST_Y_M + 0.15f, 2.24f },
                                      .half_m = 1.02f,
                                      .floor_m = LANE_FLOOR_M,
                                      .open = 0.45f,
                                      .seed = 1 };

void lane_dress(LookSet *set) {
    lane_dress_house_and_garden(set);
    look_knocker_build(set, (Vec3)LANE_KNOCKER_M, (Vec2)LANE_KNOCKER_WAY);
    pine_grow(&set->mesh, LANE_PINE_M);
}

void lane_dress_house_and_garden(LookSet *set) {
    const Vec2 at = LANE_AT_M;
    set->at = (Vec3){ at.x, at.y, 0 };
    set->pond = (Vec4)LANE_POND_M;
    lane_house_build(set);
    lane_garden_build(set);
    set->hanging[set->hanging_count++] = LANE_CURTAIN;
}
