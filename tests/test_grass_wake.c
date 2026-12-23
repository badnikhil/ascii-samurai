#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "clock.h"
#include "grass_wake.h"
#include "hash.h"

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

/* What lies still has been in one place only, however long it lies there: asking every blade about
 * every step of it is what made stones in the grass slow. */
TEST(body_that_lies_still_has_a_path_of_one_place) {
    static Grass grass;
    memset(&grass, 0, sizeof grass);
    leg_goes_on(&grass, (Vec2){ 2.9f, 1 });
    leg_goes_on(&grass, (Vec2){ 3, 1 });
    CHECK_INT(grass_wake_of(&grass, 0, 0).steps, 2);
    for (int32_t i = 0; i < GRASS_PATH_STEPS; i++) {
        leg_goes_on(&grass, (Vec2){ 3, 1 });
    }
    CHECK_INT(grass_wake_of(&grass, 0, 0).steps, 1);
}

/* Blades of every length round a path that turns: one that is said to be out of reach is not bent
 * by any step of it, and one next to the path is in reach. */
TEST(wake_out_of_reach_bends_no_blade) {
    static Grass grass;
    memset(&grass, 0, sizeof grass);
    for (int32_t i = 0; i < 20; i++) {
        leg_goes_on(&grass, (Vec2){ 0.05f * (float)i, 0.02f * (float)(i * i % 13) });
    }
    const GrassWake wakes[2] = { { .now.radius_m = -100 }, grass_wake_of(&grass, 0, 0) };
    int32_t out_of_reach = 0, bent = 0, wrong = 0;
    for (int32_t i = 0; i < 20000; i++) {
        const Vec2 lean = { hash_unit(i, 0, 1) - 0.5f, hash_unit(i, 0, 2) - 0.5f };
        const GrassRod rod = { { 5 * hash_unit(i, 0, 3) - 2, 5 * hash_unit(i, 0, 4) - 2 },
                               0.1f + hash_unit(i, 0, 5),
                               lean,
                               lean };
        const Vec2 in_wake = grass_lean_in_wake(&wakes[1], &rod, LENGTH_M);
        const Vec2 beside = grass_lean_beside(&rod, &wakes[1].now);
        const bool is_bent =
            in_wake.x != lean.x || in_wake.y != lean.y || beside.x != lean.x || beside.y != lean.y;
        const uint64_t in_reach = grass_wakes_in_reach(wakes, &rod, 2);
        bent += is_bent;
        out_of_reach += in_reach == 0;
        wrong += (is_bent && in_reach != 2) || in_reach > 2;
    }
    printf("    of 20000 blades %d are bent, %d are out of reach\n", bent, out_of_reach);
    CHECK(bent > 100);
    CHECK(out_of_reach > 8000);
    CHECK_INT(wrong, 0);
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
