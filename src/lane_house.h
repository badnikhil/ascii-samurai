/* lane_house: an old town house of timber, plaster and paper: five bays, a veranda along the south,
 * a room that one looks into, a roof of tiles. After the farmhouses of Kanto; one bay is a wide ken
 * (1.6 m), a door 1.8 m high. Places as in lane_set.h. */
#ifndef LANE_HOUSE_H
#define LANE_HOUSE_H
#include "lane_set.h"
#include "look_set.h"

/* the stone before the open door, from x, y to x, y: solid, and no higher
 * than she steps (STEP_UP_MAX_M in world.c) */
#define LANE_STEP_UP_M 0.095f
extern const Vec4 LANE_STEP_M;
void lane_house_build(LookSet *set);
/* the veranda: as high as she steps at the most (HERO_STEP_M), and the posts at its front */
#define LANE_FLOOR_M 0.45f
#define LANE_HOUSE_BAYS 5
#define LANE_POST_M 0.11f
#define LANE_EAVE_M 2.95f
#define LANE_POST_Y_M (LANE_HOUSE_SOUTH_M - LANE_DECK_M + 0.10f)
/* The door she goes in by: the right one of its bay. It runs behind the left one. */
#define LANE_DOOR_BAY 2
#define LANE_DOOR_TOP_M 2.25f
#define LANE_WALL_TOP_M 3.0f
#define LANE_DOOR_WIDE_M (0.5f * (LANE_HOUSE_EAST_M - LANE_HOUSE_WEST_M) / LANE_HOUSE_BAYS)
#define LANE_DOOR_RUNS_M (LANE_DOOR_WIDE_M - 0.03f)
extern const Vec3 LANE_DOOR_M; /* the middle of its foot when it is shut */
#define LANE_KOSHI_M 0.32f     /* the board at the foot of a paper door */
/* The camera looks in over the south and the west wall. While she is inside they, and all that is
 * over the others, are not drawn above this. */
#define LANE_CUT_M (LANE_FLOOR_M + LANE_KOSHI_M)
#define LANE_WALL_M 0.10f /* so thick the walls are, inwards from LANE_HOUSE_WEST_M and so on */
/* i: 0 .. LANE_HOUSE_BAYS */
static inline bool lane_house_has_post(int32_t i) {
    return i == 0 || i % 2 == 1;
}
static inline float lane_house_post_x(int32_t i) {
    const float bay_m = (LANE_HOUSE_EAST_M - LANE_HOUSE_WEST_M) / LANE_HOUSE_BAYS;
    return LANE_HOUSE_WEST_M + bay_m * (float)i + (i == 0 ? 0.06f : 0);
}
/* a paper lantern, its middle at `at`, on a cord from a hook at that height */
void lane_hang_lantern(LookSet *set, Vec3 at, float hook_m);
/* a paper lantern on a post of its own; its arm reaches north, below 0 south (scene_lanterns.c) */
void lane_lantern_on_post(LookSet *set, Vec2 foot, float arm_m);
#endif
