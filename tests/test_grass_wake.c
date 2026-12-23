#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "clock.h"
#include "grass_wake.h"

#define LEG_RADIUS_M 0.06f
#define WALK_MPS 1.35f
#define LENGTH_M 0.6f

static void leg_goes_on(Grass *grass, Vec2 at);
static Vec2 lean_beside_the_path(const Grass *grass, Vec2 foot);
static double tip_way_m(Vec2 a, Vec2 b);

/* A leg passes 3 cm to the north of a blade that stands by itself: it is pushed to the south, and
 * comes back over half a second, past upright, with no jump. */
TEST(blade_swings_back_behind_a_leg) {
    static Grass grass;
    memset(&grass, 0, sizeof grass);
    double furthest = 0, back = 0, longest_way = 0;
    Vec2 last = { 0, 0 };
    int32_t let_go_at = 0, moves_until = 0;
    for (int32_t i = 0; i < 120; i++) {
        const float x = WALK_MPS * (float)(i - 30) * SIM_DT_S;
        leg_goes_on(&grass, (Vec2){ x, 0.03f });
        const Vec2 lean = lean_beside_the_path(&grass, (Vec2){ 0, 0 });
        furthest = fmax(furthest, (double)-lean.y);
        back = fmax(back, (double)lean.y);
        if (x > LEG_RADIUS_M) {
            let_go_at = let_go_at == 0 ? i : let_go_at;
            longest_way = fmax(longest_way, tip_way_m(last, lean));
            moves_until = lean.x != 0 || lean.y != 0 ? i : moves_until;
        }
        last = lean;
    }
    printf("    pushed %.2f rad, back %.2f past upright, tip %.3f m a step at most\n", furthest,
           back, longest_way);
    CHECK(furthest > 0.2);
    CHECK(back > 0.02 * furthest && back < 0.3 * furthest);
    CHECK(longest_way < 0.15 * (double)LENGTH_M);
    CHECK((moves_until - let_go_at) * (double)SIM_DT_S > 0.3);
}

/* a blade that is out of the way of the whole path never moves */
TEST(blade_beside_the_path_is_its_own) {
    static Grass grass;
    memset(&grass, 0, sizeof grass);
    for (int32_t i = 0; i < 60; i++) {
        leg_goes_on(&grass, (Vec2){ WALK_MPS * (float)(i - 30) * SIM_DT_S, 0.05f });
        const Vec2 lean = lean_beside_the_path(&grass, (Vec2){ 0, -0.1f });
        CHECK_NEAR(vec2_len(lean), 0, 0);
    }
}

/* She is set down elsewhere: where she stood nothing swings back, and nothing between. */
TEST(path_ends_where_a_body_hops) {
    static Grass grass;
    memset(&grass, 0, sizeof grass);
    for (int32_t i = 0; i < 10; i++) {
        leg_goes_on(&grass, (Vec2){ 0.02f * (float)i, 0 });
    }
    CHECK_INT(grass_wake_of(&grass, 0, 0).steps, 10);
    leg_goes_on(&grass, (Vec2){ 5, 0 });
    CHECK_INT(grass_wake_of(&grass, 0, 0).steps, 1);
}

/* the wake reaches the cells along its whole path, and no others */
TEST(wake_is_beside_the_cells_that_it_can_reach) {
    static Grass grass;
    memset(&grass, 0, sizeof grass);
    for (int32_t i = 0; i < 20; i++) {
        leg_goes_on(&grass, (Vec2){ 0.2f * (float)i, 0 }); /* 0 .. 3.8 m */
    }
    const GrassWake wake = grass_wake_of(&grass, 0, 0);
    CHECK(grass_wakes_beside_row(&wake, 1, 0) == 1);
    CHECK(grass_wakes_beside_row(&wake, 1, 20) == 0);
    CHECK(grass_wakes_beside(&wake, (GroundCell){ -3, 0 }, 1) == 1); /* a blade of a metre */
    CHECK(grass_wakes_beside(&wake, (GroundCell){ -12, 0 }, 1) == 0);
    CHECK(grass_wakes_beside(&wake, (GroundCell){ 18, 0 }, 1) == 1);
    CHECK(grass_wakes_beside(&wake, (GroundCell){ 28, 0 }, 1) == 0);
}

/* the one obstacle of the grass, a step later */
static void leg_goes_on(Grass *grass, Vec2 at) {
    grass->step++;
    const uint32_t now = grass->step % GRASS_PATH_STEPS;
    grass->obstacles[0] = (GrassObstacle){
        .at_m = at, .centre_up_m = LEG_RADIUS_M, .radius_m = LEG_RADIUS_M, .is_post = true
    };
    grass->obstacle_count = 1;
    grass->path[now][0] = (GrassPlace){ at, LEG_RADIUS_M };
    grass->path_count[now] = 1;
}

/* as the picture bends a blade that stands upright by itself */
static Vec2 lean_beside_the_path(const Grass *grass, Vec2 foot) {
    const GrassWake wake = grass_wake_of(grass, 0, 0);
    GrassRod rod = { foot, LENGTH_M, { 0, 0 }, { 0, 0 } };
    rod.lean_rad = rod.from_rad = grass_lean_in_wake(&wake, &rod, LENGTH_M);
    return grass_lean_beside(&rod, &wake.now);
}

static double tip_way_m(Vec2 a, Vec2 b) {
    const GrassTip from = grass_tip(LENGTH_M, a), to = grass_tip(LENGTH_M, b);
    const Vec3 way = { to.east - from.east, to.north - from.north, to.up - from.up };
    return (double)vec3_len(way);
}
