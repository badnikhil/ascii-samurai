#include <math.h>
#include <stdio.h>

#include "check.h"

#include "shadow_fixture.h"

FIXTURE(Field, field_setup, field_teardown)

/* side view, ground cut at y = 32: the shadow of something above lies on the line and sinks a
 * little into the earth */
TEST_F(Field, cut_earth_of_the_side_view_is_dark_under_a_thing_and_less_with_depth) {
    look_north(fixture, (Vec3){ 28, 32, 2 }, 0.03125f);
    light_from(fixture, 60, 180);
    shadow_add_rod(fixture->shadows, (Vec3){ 31, 32, 1 }, 0.2f, (Vec3){ 33, 32, 1 }, 0.2f);
    REQUIRE(draw(fixture));
    CHECK(lit_at(fixture, (Vec3){ 32, 32, -0.03f }) < 0.1f);
    CHECK_NEAR(lit_at(fixture, (Vec3){ 32, 32, -0.18f }), 0.5f, 0.2f);
    CHECK_NEAR(lit_at(fixture, (Vec3){ 32, 32, -0.5f }), 1, 0.02f);
    CHECK_NEAR(lit_at(fixture, (Vec3){ 30, 32, -0.03f }), 1, 0.02f);
}

/* The sea of the side view, 1 m deep over the cut, is no wall to throw a shadow on: only the bed
 * shows it. What lies above the surface shows it as ever. */
TEST_F(Field, cut_through_the_sea_shows_no_shadow_but_its_bed_does) {
    for (int32_t is_sea = 0; is_sea < 2; is_sea++) {
        look_north(fixture, (Vec3){ 28, 32, 2 }, 0.03125f);
        light_from(fixture, 45, 90);
        fixture->shadows->sea_level_m = is_sea ? 1 : -INFINITY;
        const Shape post = shape_post((Vec3){ 33, 32, 0 }, 0.3f, 1.8f);
        shadow_add_shape(fixture->shadows, &post);
        REQUIRE(draw(fixture));
        const float in_water = lit_at(fixture, (Vec3){ 32.4f, 32, 0.6f });
        CHECK(is_sea ? in_water > 0.98f : in_water < 0.1f);
        CHECK(lit_at(fixture, (Vec3){ 32.4f, 32, 1.1f }) < 0.1f);
        CHECK(lit_at(fixture, (Vec3){ 32.4f, 32, -0.03f }) < 0.1f);
    }
}

/* what throws its shadow 8 m beside the line on which the earth is cut is not seen on it, or she
 * would stand in the shadow of every tree in the picture */
TEST_F(Field, cut_earth_shows_no_shadow_that_falls_far_from_the_line) {
    for (int32_t i = 0; i < 4; i++) {
        look_north(fixture, (Vec3){ 28, 32, 2 }, 0.03125f);
        light_from(fixture, 60, 90);
        const float y_m = i < 2 ? 32 : 40;
        const Shape post = shape_post((Vec3){ 33, y_m, 0 }, 0.3f, 2);
        if (i % 2) {
            shadow_add_shape(fixture->shadows, &post);
        } else {
            shadow_add_rod(fixture->shadows, (Vec3){ 33, y_m, 0 }, 0.3f, (Vec3){ 33, y_m, 2 },
                           0.3f);
        }
        REQUIRE(draw(fixture));
        const float lit = lit_at(fixture, (Vec3){ 32.4f, 32, -0.03f });
        CHECK(y_m > 32 ? lit > 0.98f : lit < 0.1f);
    }
}

/* The side view shows the land behind the cut a row of posts at a time. On a slope of 1 in 2 the
 * edge of a shadow that runs north-east has to move with every cell upwards. */
TEST_F(Field, shadow_on_the_slope_behind_the_cut_has_no_steps) {
    for (int32_t i = 0; i < LAND_POSTS * LAND_POSTS; i++) {
        land_m[i] = fmaxf((float)(i / LAND_POSTS) - 32, 0) * 0.5f;
    }
    fixture->shadows->posts_hash++;
    fixture->shadows->highest_m = 16;
    look_north(fixture, (Vec3){ 28, 32, 3 }, 0.03125f);
    light_from(fixture, 50, 225);
    Grid *world = &fixture->out.world;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        const float up_m = 3 - ((float)(i / world->cols) + 0.5f) * 2 * 0.03125f;
        world->depth_m[i] = up_m > 0 ? 32 + ceilf(up_m * 2) : 32;
        world->depth_m[i] -= 32; /* counted from the plane through the corner */
    }
    /* a wall whose western edge the light passes at x = 26 + (y - 26) */
    const Shape wall = shape_wall((Vec3){ 36, 26, 0 }, (Vec2){ 10, 0.05f }, 30);
    shadow_add_shape(fixture->shadows, &wall);
    REQUIRE(draw(fixture));
    float edge_m[2];
    for (int32_t i = 0; i < 2; i++) { /* 0.2 m and 0.8 m north of the same post row */
        edge_m[i] = 28;
        const float up_m = i ? 0.9f : 0.6f;
        while (edge_m[i] < 38 && lit_at(fixture, (Vec3){ edge_m[i], 32, up_m }) > 0.5f) {
            edge_m[i] += 0.01f;
        }
    }
    CHECK_NEAR(edge_m[1] - edge_m[0], 0.6f, 0.1f);
}
