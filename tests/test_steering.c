/* steering: a body that turns no quicker than it can, keeps its distance and finds its way round
 * what stands there */
#include "steering.h"

#include "check.h"

static const WalkerLimits LIMITS = { 2, 4, 5, 2 };

typedef struct {
    Terrain land;
    Colliders things;
} Yard;
static bool yard_setup(Yard *fixture) {
    return terrain_init(&fixture->land, 64, 64) && colliders_init(&fixture->things, 16);
}
static void yard_teardown(Yard *fixture) {
    colliders_shutdown(&fixture->things);
    terrain_shutdown(&fixture->land);
}
FIXTURE(Yard, yard_setup, yard_teardown)

static WayAhead way_of(const Yard *yard) {
    return (WayAhead){ &yard->land, &yard->things, 0.3f, 0.6f, 0.3f, 0.25f, false, 0 };
}

TEST(speeds_up_and_brakes_no_quicker_than_its_limits) {
    Stepper w = { { 0, 0 }, 0, 0, 0 };
    for (int32_t i = 0; i < 50; i++) {
        walker_steer(&w, (Vec2){ 3, 0 }, &LIMITS, 0.01f);
    }
    CHECK_NEAR(w.speed_mps, 1.0, 1e-4); /* 2 m/s2 for half a second */
    CHECK_NEAR(w.at_m.x, 0.255, 1e-4);  /* the sum of 1..50 steps of 0.2 mm */
    for (int32_t i = 0; i < 10; i++) {
        walker_steer(&w, (Vec2){ 0, 0 }, &LIMITS, 0.01f);
    }
    CHECK_NEAR(w.speed_mps, 0.6, 1e-4);
}

/* at 5 m/s and 5 m/s2 across it turns 1 rad/s: a circle of 5 m */
TEST(turns_in_a_curve_as_wide_as_its_feet_hold) {
    Stepper w = { { 0, 0 }, 0, 5, 0 };
    const WalkerLimits strong = { 1000, 0, 5, 9 };
    walker_steer(&w, (Vec2){ 0, 5 }, &strong, 0.01f);
    CHECK_NEAR(w.turn_radps, 1.0, 1e-3);
    w.speed_mps = 0.5f; /* on the spot the other limit holds */
    walker_steer(&w, (Vec2){ -5, 0 }, &strong, 0.01f);
    CHECK_NEAR(w.turn_radps, 9.0, 1e-2);
}

TEST(does_not_run_backwards_to_what_is_behind_it) {
    Stepper w = { { 0, 0 }, 0, 0, 0 };
    for (int32_t i = 0; i < 400; i++) {
        walker_steer(&w, steer_to(w.at_m, (Vec2){ -6, 0 }, 2, 1), &LIMITS, 0.01f);
        CHECK(w.speed_mps >= 0);
    }
    CHECK(fabsf(fabsf(w.heading_rad) - PI_F) < 0.3f);
    CHECK(w.at_m.x < -2);
}

TEST(slows_down_where_it_arrives) {
    CHECK_NEAR(vec2_len(steer_to((Vec2){ 0, 0 }, (Vec2){ 9, 0 }, 2, 3)), 2.0, 1e-5);
    CHECK_NEAR(vec2_len(steer_to((Vec2){ 0, 0 }, (Vec2){ 1.5f, 0 }, 2, 3)), 1.0, 1e-5);
    CHECK_NEAR(vec2_len(steer_to((Vec2){ 4, 4 }, (Vec2){ 4, 4 }, 2, 3)), 0.0, 1e-9);
}

TEST(neighbours_push_a_third_as_much_for_every_fall_off) {
    const Vec2 touch = steer_apart((Vec2){ 1, 0 }, (Vec2){ 0, 0 }, 0, 2, 0.5f);
    const Vec2 farther = steer_apart((Vec2){ 1, 0 }, (Vec2){ 0, 0 }, 0.5f, 2, 0.5f);
    CHECK_NEAR(touch.x, 2.0, 1e-5);
    CHECK_NEAR(farther.x, 2 * 0.367879, 1e-5);
    CHECK_NEAR(steer_apart((Vec2){ 1, 1 }, (Vec2){ 1, 1 }, 0, 2, 0.5f).x, 2.0, 1e-5);
}

TEST_F(Yard, goes_round_a_wall_and_keeps_its_speed) {
    const Shape wall = shape_wall((Vec3){ 20, 14, 0 }, (Vec2){ 0.1f, 2 }, 2);
    colliders_add(&fixture->things, &wall, &SURFACE_WOOD);
    const WayAhead way = way_of(fixture);
    const Vec2 free = steer_clear(&way, (Vec2){ 10, 14 }, (Vec2){ 2, 0 }, 3);
    CHECK_NEAR(free.x, 2.0, 1e-6);
    CHECK_NEAR(free.y, 0.0, 1e-6);
    const Vec2 round_it = steer_clear(&way, (Vec2){ 18, 15 }, (Vec2){ 2, 0 }, 3);
    CHECK(round_it.y > 0.5f); /* its near end is to the left */
    CHECK_NEAR(vec2_len(round_it), 2.0, 1e-5);
    CHECK(way_is_free(&way, (Vec2){ 18, 15 }, vec2_norm(round_it), 3));
}

TEST_F(Yard, steps_over_what_is_low) {
    const Shape log = shape_wall((Vec3){ 20, 14, 0 }, (Vec2){ 0.1f, 2 }, 0.2f);
    colliders_add(&fixture->things, &log, &SURFACE_WOOD);
    WayAhead way = way_of(fixture);
    CHECK(way_is_free(&way, (Vec2){ 18, 14 }, (Vec2){ 1, 0 }, 3));
    way.steps_over_m = 0.1f;
    CHECK(!way_is_free(&way, (Vec2){ 18, 14 }, (Vec2){ 1, 0 }, 3));
}

TEST_F(Yard, keeps_out_of_the_sea_off_cliffs_and_on_the_map) {
    WayAhead way = way_of(fixture);
    for (int32_t y = 0; y < 64; y++) {
        for (int32_t x = 0; x < 64; x++) {
            const float height_m = x < 10 ? -2.0f : x > 50 ? 6.0f : 0;
            fixture->land.height[x + y * 64] = height_m;
        }
    }
    fixture->land.sea_level_m = -1;
    CHECK(!way_is_free(&way, (Vec2){ 12, 30 }, (Vec2){ -1, 0 }, 6));
    CHECK(!way_is_free(&way, (Vec2){ 48, 30 }, (Vec2){ 1, 0 }, 6));
    CHECK(way_is_free(&way, (Vec2){ 30, 30 }, (Vec2){ 1, 0 }, 6));
    CHECK(!way_is_free(&way, (Vec2){ 30, 3 }, (Vec2){ 0, -1 }, 6));
}
