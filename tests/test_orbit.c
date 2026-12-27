/* the camera of the world view and its matrices */
#include "check.h"

#include <math.h>

#include "clock.h"
#include "hero_motion.h"
#include "orbit.h"
#include "physics_constants.h"
#include "rng.h"
#include "world.h"

#define ASPECT (16.0f / 9.0f)
#define POSTS 129
#define HILL_M 14.0f
#define CLEAR_M 0.25f /* a little less than the camera keeps: it is asked between its samples */
#define TRIES 400

typedef struct {
    Terrain terrain;
} Hills;

static bool hills_setup(Hills *fixture);
static void hills_teardown(Hills *fixture);
static Vec3 on_screen(const Mat4 *to_screen, Vec3 at);
static Vec3 feet_at(const Terrain *t, float x, float y);

FIXTURE(Hills, hills_setup, hills_teardown)

TEST(perspective_puts_what_is_ahead_in_the_middle_and_right_to_the_right) {
    const OrbitView view = { { 3, 4, 5 }, { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, 10,
                             ORBIT_HALF_VIEW, 0 };
    const Mat4 to_screen = orbit_matrix(&view, (Vec3){ 0, 0, 0 }, ASPECT);
    const Vec3 ahead = on_screen(&to_screen, (Vec3){ 3, 14, 5 });
    CHECK_NEAR(ahead.x, 0, 1e-5);
    CHECK_NEAR(ahead.y, 0, 1e-5);
    /* the edge of the picture lies half a view away */
    const float edge_m = 10 * ORBIT_HALF_VIEW;
    CHECK_NEAR(on_screen(&to_screen, (Vec3){ 3, 14, 5 + edge_m }).y, 1, 1e-4);
    CHECK_NEAR(on_screen(&to_screen, (Vec3){ 3 + edge_m * ASPECT, 14, 5 }).x, 1, 1e-4);
    /* nearer is a smaller depth, from -1 at the near plane */
    CHECK_NEAR(on_screen(&to_screen, (Vec3){ 3, 4 + ORBIT_NEAR_M, 5 }).z, -1, 1e-3);
    CHECK(ahead.z < on_screen(&to_screen, (Vec3){ 3, 24, 5 }).z);
}

TEST_F(Hills, camera_never_enters_the_ground_and_always_has_her_in_the_picture) {
    Rng rng;
    rng_seed(&rng, 3);
    for (int32_t i = 0; i < TRIES; i++) {
        const Vec3 feet =
            feet_at(&fixture->terrain, 20 + 88 * rng_unit(&rng), 20 + 88 * rng_unit(&rng));
        Orbit orbit = orbit_start(feet);
        orbit.distance_m = orbit.prev_distance_m = 7 + 33 * rng_unit(&rng);
        const OrbitView view = orbit_view(&orbit, &fixture->terrain, 1);
        CHECK(view.eye.z > terrain_height(&fixture->terrain, view.eye.x, view.eye.y) + CLEAR_M);
        const Mat4 to_screen = orbit_matrix(&view, (Vec3){ 0, 0, 0 }, ASPECT);
        const Vec3 her = on_screen(&to_screen, vec3_add(feet, (Vec3){ 0, 0, 1 }));
        CHECK(fabsf(her.x) < 0.5f && fabsf(her.y) < 0.5f && her.z < 1);
    }
}

TEST(camera_rises_over_a_hill_in_its_place) {
    Terrain steep;
    REQUIRE(terrain_init(&steep, POSTS, POSTS));
    Orbit orbit = orbit_start((Vec3){ 64, 64, 0 });
    const OrbitView level = orbit_view(&orbit, &steep, 1);
    terrain_add_hill(&steep, (Vec2){ level.eye.x, level.eye.y }, 40, 4);
    CHECK(terrain_height(&steep, 64, 64) < 0.1f); /* she stands on the level beside it */
    const OrbitView view = orbit_view(&orbit, &steep, 1);
    CHECK(view.eye.z > terrain_height(&steep, view.eye.x, view.eye.y));
    CHECK(view.eye.z > level.eye.z + 15);
    terrain_shutdown(&steep);
}

TEST_F(Hills, she_stands_in_the_middle_small_at_first_and_large_after_the_zoom_key) {
    const Vec3 feet = feet_at(&fixture->terrain, 10, 10); /* level ground */
    const float least[ORBIT_DISTANCES] = { 1 / 7.0f, 0.33f }, most[] = { 1 / 5.0f, 0.55f };
    Orbit orbit = orbit_start(feet);
    for (int32_t stage = 0; stage < ORBIT_DISTANCES; stage++) {
        const OrbitView view = orbit_view(&orbit, &fixture->terrain, 1);
        const Mat4 to_screen = orbit_matrix(&view, (Vec3){ 0, 0, 0 }, ASPECT);
        const Vec3 bottom = on_screen(&to_screen, feet);
        const Vec3 top = on_screen(&to_screen, vec3_add(feet, (Vec3){ 0, 0, 1.65f }));
        CHECK_NEAR(top.x, 0, 0.01);
        CHECK(fabsf(top.y + bottom.y) < 0.1f);
        const float share = (top.y - bottom.y) / 2;
        CHECK(share > least[stage] && share < most[stage]);
        orbit_next_stage(&orbit);
        orbit_come_to(&orbit, feet);
    }
}

/* the highest place it can see is below it: neither horizon nor sky */
TEST(picture_never_reaches_the_horizon) {
    Terrain level;
    REQUIRE(terrain_init(&level, POSTS, POSTS));
    Orbit orbit = orbit_start((Vec3){ 64, 64, 0 });
    for (int32_t clicks = -30; clicks <= 30; clicks++) {
        orbit = orbit_start((Vec3){ 64, 64, 0 });
        orbit_move_in(&orbit, (float)clicks);
        orbit_come_to(&orbit, orbit.follow);
        const OrbitView view = orbit_view(&orbit, &level, 1);
        CHECK(view.fwd.z + ORBIT_HALF_VIEW * view.up.z < -0.3f);
    }
    terrain_shutdown(&level);
}

/* at every distance: near the middle while she walks, and in it soon after she stops */
TEST(she_comes_back_to_the_middle_at_every_zoom) {
    Terrain level;
    REQUIRE(terrain_init(&level, POSTS, POSTS));
    for (int32_t i = 0; i < 8 * 4; i++) {
        const float way = (float)(i % 8) * TAU_F / 8;
        Orbit orbit = orbit_start((Vec3){ 64, 64, 0 });
        orbit.wanted_m = (const float[]){ 7, 11, 24, 40 }[i / 8]; /* it zooms while she walks */
        Vec3 feet = { 64, 64, 0 };
        for (int32_t step = 0; step < 4 * SIM_HZ; step++) {
            const float mps = step < 2 * SIM_HZ ? 1.4f : 0;
            feet.x += mps * cosf(way) * SIM_DT_S;
            feet.y += mps * sinf(way) * SIM_DT_S;
            orbit_step(&orbit, feet, SIM_DT_S);
            const OrbitView view = orbit_view(&orbit, &level, 1);
            const Mat4 to_screen = orbit_matrix(&view, (Vec3){ 0, 0, 0 }, ASPECT);
            const float aside = fabsf(on_screen(&to_screen, feet).x);
            CHECK(aside < 0.1f); /* 1 is the edge */
            CHECK(step < 3 * SIM_HZ || aside < 0.01f);
        }
    }
    terrain_shutdown(&level);
}

TEST(she_never_leaves_the_picture_at_a_sprint) {
    Terrain level;
    REQUIRE(terrain_init(&level, POSTS, POSTS));
    for (int32_t i = 0; i < 8 * 5; i++) {
        const float way = (float)(i % 8) * TAU_F / 8;
        const float distance_m = (const float[]){ 7, 11, 16, 24, 40 }[i / 8];
        const Vec3 start = { 64 - 6 * cosf(way), 64 - 6 * sinf(way), 0 };
        Orbit orbit = orbit_start(start);
        orbit.distance_m = orbit.prev_distance_m = orbit.wanted_m = distance_m;
        for (int32_t step = 1; step <= 2 * SIM_HZ; step++) {
            const float far_m = HERO_SPRINT_MPS * (float)step * SIM_DT_S;
            const Vec3 feet = { start.x + far_m * cosf(way), start.y + far_m * sinf(way), 0 };
            orbit_step(&orbit, feet, SIM_DT_S);
            const OrbitView view = orbit_view(&orbit, &level, 1);
            const Mat4 to_screen = orbit_matrix(&view, (Vec3){ 0, 0, 0 }, ASPECT);
            const Vec3 bottom = on_screen(&to_screen, feet);
            const Vec3 top = on_screen(&to_screen, vec3_add(feet, (Vec3){ 0, 0, 1.0f }));
            CHECK(fabsf(bottom.x) < 1 && bottom.y > -1 && top.y < 1);
        }
    }
    terrain_shutdown(&level);
}

/* close to her a jump is half as high as the picture, and rock is as steep as 45 degrees */
TEST(she_stays_in_the_picture_in_a_jump_and_on_steep_rock) {
    for (int32_t i = 0; i < 3 * 3 * 2; i++) {
        const float slope = (const float[]){ 0, -1, 1 }[i / 6];
        const float mps = slope != 0 ? HERO_RUN_MPS : HERO_SPRINT_MPS;
        const bool jumps = slope == 0;
        const float distance_m = (const float[]){ 7, 11, 24 }[i / 2 % 3];
        const float way = PI_F / 3 + (float)(i % 2) * PI_F; /* up and down the screen */
        Terrain land;
        REQUIRE(terrain_init(&land, POSTS, POSTS));
        const Vec2 ahead = { cosf(way), sinf(way) };
        for (int32_t post = 0; post < POSTS * POSTS; post++) {
            const Vec2 off = { (float)(post % POSTS) - 64, (float)(post / POSTS) - 64 };
            land.height[post] = slope * vec2_dot(off, ahead);
        }
        terrain_update_height_bounds(&land);
        Orbit orbit = orbit_start((Vec3){ 64, 64, 0 });
        orbit.distance_m = orbit.prev_distance_m = orbit.wanted_m = distance_m;
        float worst = 0;
        for (int32_t step = 1; step <= 2 * SIM_HZ; step++) {
            const float t_s = (float)step * SIM_DT_S, far_m = mps * t_s;
            const float in_air_s = fmodf(t_s, 2 * JUMP_MPS / GRAVITY_MPS2);
            const float up_m = jumps ? JUMP_MPS * in_air_s - GRAVITY_MPS2 / 2 * in_air_s * in_air_s
                                     : slope * far_m;
            const Vec3 feet = { 64 + far_m * ahead.x, 64 + far_m * ahead.y, up_m };
            orbit_step(&orbit, feet, SIM_DT_S);
            const OrbitView view = orbit_view(&orbit, &land, 1);
            const Mat4 to_screen = orbit_matrix(&view, (Vec3){ 0, 0, 0 }, ASPECT);
            const float top = on_screen(&to_screen, vec3_add(feet, (Vec3){ 0, 0, 1.65f })).y;
            worst = fmaxf(worst, fmaxf(top, -on_screen(&to_screen, feet).y));
        }
        CHECK_NEAR(worst, 0, 1);
        terrain_shutdown(&land);
    }
}

TEST(camera_starts_and_stops_without_a_jerk) {
    Orbit orbit = orbit_start((Vec3){ 0, 0, 0 });
    float x_m = 0, most_mps = 0;
    Vec3 before = orbit.follow_mps;
    for (int32_t i = 0; i < 6 * SIM_HZ; i++) {
        x_m += i < 3 * SIM_HZ ? HERO_SPRINT_MPS * SIM_DT_S : 0;
        orbit_step(&orbit, (Vec3){ x_m, 0, 0 }, SIM_DT_S);
        most_mps = fmaxf(most_mps, vec3_len(vec3_sub(orbit.follow_mps, before)));
        before = orbit.follow_mps;
    }
    CHECK(most_mps > 0.05f && most_mps < 0.4f); /* in one step; nailed to her it were 6.5 */
    CHECK(vec3_len(orbit.follow_mps) < 1e-3f);
}

TEST(camera_catches_up_with_her_and_the_wheel_stops_at_both_ends) {
    Orbit orbit = orbit_start((Vec3){ 0, 0, 0 });
    for (int32_t i = 0; i < 4 * SIM_HZ; i++) {
        orbit_step(&orbit, (Vec3){ 30, 0, 1 }, SIM_DT_S);
    }
    CHECK(fabsf(orbit.follow.x - 30) < 0.01f);
    CHECK_NEAR(orbit.follow.z, 1, 1e-2);
    orbit_move_in(&orbit, 500);
    const float nearest_m = orbit.wanted_m;
    orbit_move_in(&orbit, 1);
    CHECK(orbit.wanted_m == nearest_m && nearest_m > 1);
    orbit_move_in(&orbit, -500);
    CHECK(orbit.wanted_m > nearest_m && orbit.wanted_m < 100);
}

static bool hills_setup(Hills *fixture) {
    if (!terrain_init(&fixture->terrain, POSTS, POSTS)) {
        return false;
    }
    fixture->terrain.sea_level_m = -5;
    terrain_add_hill(&fixture->terrain, (Vec2){ 64, 64 }, HILL_M, 24);
    terrain_add_hill(&fixture->terrain, (Vec2){ 90, 40 }, HILL_M / 2, 12);
    return true;
}

static void hills_teardown(Hills *fixture) {
    terrain_shutdown(&fixture->terrain);
}

static Vec3 on_screen(const Mat4 *to_screen, Vec3 at) {
    const Vec4 p = mat4_point(to_screen, at);
    return (Vec3){ p.x / p.w, p.y / p.w, p.z / p.w };
}

static Vec3 feet_at(const Terrain *t, float x, float y) {
    return (Vec3){ x, y, terrain_height(t, x, y) };
}

/* he holds the key: the sky comes into the picture with her still in it; he lets go: all as before */
TEST(camera_sinks_behind_her_while_he_looks_up) {
    Terrain level;
    REQUIRE(terrain_init(&level, 64, 64));
    const Vec3 feet = { 32, 32, 0 };
    Orbit orbit = orbit_start(feet);
    const OrbitView usual = orbit_view(&orbit, &level, 1);
    orbit.looks_up = true;
    for (int32_t i = 0; i < 180; i++) {
        orbit_step(&orbit, feet, 1.0f / 60);
    }
    const OrbitView low = orbit_view(&orbit, &level, 1);
    CHECK(low.fwd.z > 0.03f);
    CHECK_NEAR(vec3_dot(low.right, usual.right), 1, 1e-5); /* it never turns */
    const Vec3 to_feet = vec3_sub(feet, low.eye);
    CHECK(vec3_dot(to_feet, low.up) / vec3_dot(to_feet, low.fwd) > -ORBIT_HALF_VIEW);
    orbit.looks_up = false;
    for (int32_t i = 0; i < 300; i++) {
        orbit_step(&orbit, feet, 1.0f / 60);
    }
    CHECK_NEAR(orbit_view(&orbit, &level, 1).eye.z, usual.eye.z, 1e-3);
    terrain_shutdown(&level);
}

/* a wall behind her: he looks up, and the camera stops before it; it goes back when the wall ends */
TEST(camera_that_looks_up_stops_before_a_wall) {
    Terrain level;
    Colliders solid;
    REQUIRE(terrain_init(&level, 64, 64));
    REQUIRE(colliders_init(&solid, 8));
    const Vec3 feet = { 32, 32, 0 };
    Orbit orbit = orbit_start(feet);
    const Vec2 behind = { -cosf(orbit.yaw_rad), -sinf(orbit.yaw_rad) };
    const Shape house = shape_wall((Vec3){ 32 + 20 * behind.x, 32 + 20 * behind.y, -1 },
                                   (Vec2){ 3, 3 }, 6);
    const ColliderId id = colliders_add(&solid, &house, &SURFACE_WOOD);
    orbit.looks_up = true;
    for (int32_t i = 0; i < 300; i++) {
        orbit_keep_clear(&orbit, &level, &solid);
        orbit_step(&orbit, feet, SIM_DT_S);
        CHECK(shape_gap(&house, orbit_view(&orbit, &level, 1).eye).gap_m > 0.1f);
    }
    const OrbitView view = orbit_view(&orbit, &level, 1);
    CHECK(view.far_m > 12 && view.far_m < 17);
    CHECK_NEAR(view.far_m * view.half_view, 24 * ORBIT_HALF_VIEW, 0.1); /* she is as large */
    colliders_remove(&solid, id);
    for (int32_t i = 0; i < 300; i++) {
        orbit_keep_clear(&orbit, &level, &solid);
        orbit_step(&orbit, feet, SIM_DT_S);
    }
    CHECK_NEAR(orbit_view(&orbit, &level, 1).far_m, 24, 0.3);
    colliders_shutdown(&solid);
    terrain_shutdown(&level);
}
