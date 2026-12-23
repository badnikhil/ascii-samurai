/* What the shadow pass draws, read back from the picture: white paper in every cell, light 1, and
 * nothing left in a shadow, so that a cell's brightness is the part of the light that gets there.
 */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <GL/glcorearb.h>

#include "glr.h"
#include "hash.h"
#include "hidden_gl.h"
#include "noise.h"
#include "view_layers.h"

#define COLS 160 /* the world grid; its cells are 6x12 px */
#define ROWS 80
#define CELL_W 6
#define CELL_H 12
#define FB_W (COLS * CELL_W)
#define FB_H (ROWS * CELL_H)
#define FINE_W (CELL_W / FINE_SCALE)
#define FINE_H (CELL_H / FINE_SCALE)
#define LAND_POSTS 64
#define SOLID 255
#define POST_RADIUS_M 0.1f
#define DEG (3.14159265f / 180)

typedef struct {
    Atlas world, fine, hero;
    ViewOut out;
    GlrFrame frame;
    GlrGrade grade;
    Shadows *shadows;
    const char *path;
    bool gl_open;
} Field;

/* too large for the stack */
static float land_m[LAND_POSTS * LAND_POSTS];
static uint8_t pixels[FB_W * FB_H * 3], before[FB_W * FB_H * 3];

static const Rgb WHITE = { 255, 255, 255 };

static bool field_setup(Field *fixture);
static void field_teardown(Field *fixture);
static bool make_solid(Atlas *atlas, int32_t cell_w, int32_t cell_h);
static void look_down(Field *field, Vec2 west_north, float cell_m);
static void look_north(Field *field, Vec3 west_top, float cell_m);
static void light_from(Field *field, float altitude_deg, float azimuth_deg);
static void add_post(Field *field, Vec2 at, float radius_m, float height_m);
static void raise_ridge(Field *field);
static void roughen_land(Field *field);
static void find_gl(const char *name, void *out_function);
static bool draw(Field *field);
static Rgb pixel_at(const Field *field, Vec3 at);
static Rgb cell_pixel(CellPos cell);
static float lit_of(Rgb pixel);
static int32_t first_dark_px(int32_t row);
static float lit_at(const Field *field, Vec3 at);
static float where_lit(const Field *field, Vec3 from, Vec3 step, float part);

FIXTURE(Field, field_setup, field_teardown)

/* a post of 2 m: 7.46, 3.46 and 1.15 m long, away from the light */
TEST_F(Field, shadow_of_a_post_is_as_long_as_the_light_is_low_and_points_away_from_it) {
    static const float ALTITUDES[] = { 15, 30, 60 }, AZIMUTHS[] = { 0, 70, 200, 310 };
    for (int32_t i = 0; i < 3; i++) {
        for (int32_t k = 0; k < 4; k++) {
            const float cell_m = i == 0 ? 0.1f : 0.05f;
            look_down(fixture, (Vec2){ 32 - 160 * cell_m, 32 + 80 * cell_m }, cell_m);
            light_from(fixture, ALTITUDES[i], AZIMUTHS[k]);
            add_post(fixture, (Vec2){ 32, 32 }, POST_RADIUS_M, 2);
            REQUIRE(draw(fixture));
            const Vec3 to_light = fixture->shadows->to_light;
            const float level = hypotf(to_light.x, to_light.y);
            const Vec3 away = { -to_light.x / level, -to_light.y / level, 0 };
            const Vec3 foot = { 32, 32, 0 };
            const float long_m = 2 / tanf(ALTITUDES[i] * DEG);
            const float seen_m = where_lit(fixture, vec3_add(foot, vec3_scale(away, 0.3f)),
                                           vec3_scale(away, 0.01f), 0.5f);
            CHECK_NEAR(seen_m + 0.3f, long_m + POST_RADIUS_M, 1.5f * cell_m);
            /* near the tip a place 3 degrees beside the middle line, or 0.2 m, is out of it */
            const float far_m = long_m * 0.9f;
            CHECK(lit_at(fixture, vec3_add(foot, vec3_scale(away, far_m))) < 0.35f);
            const float off_m = fmaxf(far_m * tanf(3 * DEG), 0.2f);
            const Vec3 left = { -away.y * off_m, away.x * off_m, 0 };
            CHECK(lit_at(fixture, vec3_add(vec3_add(foot, vec3_scale(away, far_m)), left)) > 0.65f);
        }
    }
}

TEST_F(Field, light_from_straight_above_leaves_no_shadow_beside_a_post_and_its_top_is_lit) {
    look_down(fixture, (Vec2){ 24, 36 }, 0.05f);
    light_from(fixture, 90, 0);
    add_post(fixture, (Vec2){ 32, 32 }, 0.4f, 2);
    /* the figure cells over the northern half show its top, 2 m nearer than the ground */
    Grid *fine = &fixture->out.fine;
    for (int32_t i = 0; i < fine->cols * fine->rows / 2; i++) {
        fine->cells[i] = cell_of('#', WHITE);
        fine->depth_m[i] = -2;
    }
    REQUIRE(draw(fixture));
    CHECK_NEAR(lit_at(fixture, (Vec3){ 32, 32.2f, 0 }), 1, 0.02f);
    CHECK(lit_at(fixture, (Vec3){ 32, 31.8f, 0 }) < 0.02f);
    CHECK_NEAR(lit_at(fixture, (Vec3){ 32.6f, 31.8f, 0 }), 1, 0.02f);
}

/* the disc of the sun is 0.0093 wide at a distance of 1: 0.18 m at 19 m, and the cell's own blur */
TEST_F(Field, edge_is_soft_in_proportion_to_the_way_from_what_casts_it) {
    look_down(fixture, (Vec2){ 14.5f, 32.4f }, 0.01f);
    light_from(fixture, 30, 90);
    add_post(fixture, (Vec2){ 32, 32 }, 0.2f, 10);
    REQUIRE(draw(fixture));
    const Vec3 middle = { 32 - 16.4f, 32, 0 }, north = { 0, 0.002f, 0 };
    const float width_m =
        where_lit(fixture, middle, north, 0.9f) - where_lit(fixture, middle, north, 0.1f);
    /* smoothstep gets from 0.1 to 0.9 in 0.608 of its width */
    CHECK_REL(width_m / 0.608f, 0.0093f * 19, 0.3f);
}

/* a ridge of 4 m from south to north, and the light 30 degrees high in the west */
TEST_F(Field, ridge_throws_its_shadow_over_the_valley_behind_it) {
    raise_ridge(fixture);
    look_down(fixture, (Vec2){ 16, 36 }, 0.05f);
    light_from(fixture, 30, 270);
    REQUIRE(draw(fixture));
    CHECK(lit_at(fixture, (Vec3){ 24, 32, 0 }) < 0.02f);
    CHECK_NEAR(23 + where_lit(fixture, (Vec3){ 23, 32, 0 }, (Vec3){ 0.01f, 0, 0 }, 0.5f),
               20 + 4 / tanf(30 * DEG), 0.3f);
    CHECK_NEAR(lit_at(fixture, (Vec3){ 28, 32, 0 }), 1, 0.02f);
    CHECK_NEAR(lit_at(fixture, (Vec3){ 18.5f, 32, 0 }), 1, 0.02f);
}

/* the same ridge 40 m away, by a light 3 degrees high */
TEST_F(Field, distant_ridge_still_shades) {
    raise_ridge(fixture);
    look_down(fixture, (Vec2){ 52, 36 }, 0.05f);
    light_from(fixture, 3, 270);
    REQUIRE(draw(fixture));
    CHECK(lit_at(fixture, (Vec3){ 59, 32, 0 }) < 0.02f);
}

/* the land is sent again when it has changed, and not only at the start */
TEST_F(Field, land_that_rises_throws_a_shadow_from_then_on) {
    look_down(fixture, (Vec2){ 16, 36 }, 0.05f);
    light_from(fixture, 30, 270);
    REQUIRE(draw(fixture));
    CHECK_NEAR(lit_at(fixture, (Vec3){ 24, 32, 0 }), 1, 0.02f);
    raise_ridge(fixture);
    REQUIRE(draw(fixture));
    CHECK(lit_at(fixture, (Vec3){ 24, 32, 0 }) < 0.02f);
}

/* from close by to the whole map: cells of 3 cm to 60 cm, the light 12 degrees high */
TEST_F(Field, level_ground_does_not_shade_itself_at_any_zoom) {
    static const float CELLS_M[] = { 0.03125f, 0.125f, 0.3f, 0.6f };
    for (int32_t i = 0; i < 4; i++) {
        look_down(fixture, (Vec2){ 32 - 40 * CELLS_M[i], 32 + 40 * CELLS_M[i] }, CELLS_M[i]);
        light_from(fixture, 12, 250);
        REQUIRE(draw(fixture));
        CHECK_NEAR(lit_at(fixture, (Vec3){ 32, 32, 0 }), 1, 0.02f);
    }
}

/* Slopes that shade themselves under a low sun, one second of the day after the other: no cell
 * goes on and off. */
TEST_F(Field, rough_land_does_not_sparkle_while_the_sun_sinks) {
    enum { FRAMES = 60 };
    static float last[ROWS * FINE_SCALE][COLS * FINE_SCALE];
    roughen_land(fixture);
    float most = 0;
    int32_t in_shadow = 0;
    for (int32_t i = 0; i < FRAMES; i++) {
        look_down(fixture, (Vec2){ 24, 40 }, 0.0625f);
        light_from(fixture, 8 - 0.004f * (float)i, 290);
        REQUIRE(draw(fixture));
        for (int32_t row = 0; row < ROWS * FINE_SCALE; row++) {
            for (int32_t col = 0; col < COLS * FINE_SCALE; col++) {
                const float now = lit_of(cell_pixel((CellPos){ col, row }));
                most = fmaxf(most, i > 0 ? fabsf(now - last[row][col]) : 0);
                in_shadow += now < 0.1f;
                last[row][col] = now;
            }
        }
    }
    const float shaded = (float)in_shadow / (FRAMES * ROWS * COLS * FINE_SCALE * FINE_SCALE);
    CHECK(shaded > 0.1f && shaded < 0.8f);
    CHECK(most < 0.15f);
}

/* as in the game: a cell is twice as deep, north to south, as it is wide */
TEST_F(Field, thin_slanting_shadow_does_not_break_into_dashes) {
    look_down(fixture, (Vec2){ 28, 36 }, 0.03125f);
    fixture->shadows->per_row = (Vec3){ 0, -0.0625f, 0 };
    light_from(fixture, 90, 0);
    shadow_add_rod(fixture->shadows, (Vec3){ 29, 31.8f, 1 }, 0.015f, (Vec3){ 33, 32.9f, 1 },
                   0.015f);
    REQUIRE(draw(fixture));
    float darkest = 1, palest = 0;
    for (int32_t i = 0; i < 100; i++) { /* across the shadow at each place along it */
        const Vec3 on =
            vec3_lerp((Vec3){ 29.3f, 31.8825f, 0 }, (Vec3){ 32.7f, 32.8175f, 0 }, (float)i / 99);
        float least = 1;
        for (int32_t k = -4; k <= 4; k++) {
            least = fminf(least, lit_at(fixture, vec3_add(on, (Vec3){ 0, 0.02f * (float)k, 0 })));
        }
        darkest = fminf(darkest, least);
        palest = fmaxf(palest, least);
    }
    CHECK(palest - darkest < 0.25f);
}

/* a post and a rod 2 m over the ground, light 45 degrees high: it is light under them */
TEST_F(Field, floating_thing_shades_the_ground_only_where_its_shadow_falls) {
    look_down(fixture, (Vec2){ 28, 36 }, 0.05f);
    light_from(fixture, 45, 90);
    const Shape post = shape_post((Vec3){ 34, 33, 2 }, 0.2f, 1);
    shadow_add_shape(fixture->shadows, &post);
    shadow_add_rod(fixture->shadows, (Vec3){ 34, 31, 2 }, 0.2f, (Vec3){ 34, 31, 3 }, 0.2f);
    REQUIRE(draw(fixture));
    for (float y_m = 31; y_m < 34; y_m += 2) {
        CHECK_NEAR(lit_at(fixture, (Vec3){ 33, y_m, 0 }), 1, 0.02f);
        CHECK(lit_at(fixture, (Vec3){ 31.5f, y_m, 0 }) < 0.02f);
        CHECK_NEAR(lit_at(fixture, (Vec3){ 30.4f, y_m, 0 }), 1, 0.02f);
    }
}

/* 2 m from south to north and 0.4 m thick: its shadow to the west is 2 m wide, to the south 0.4 */
TEST_F(Field, wall_has_length_and_thickness) {
    for (int32_t i = 0; i < 2; i++) {
        look_down(fixture, (Vec2){ 28, 36 }, 0.05f);
        light_from(fixture, 45, i ? 0 : 90);
        const Shape wall = shape_wall((Vec3){ 32, 32, 0 }, (Vec2){ 0.2f, 1 }, 2);
        shadow_add_shape(fixture->shadows, &wall);
        REQUIRE(draw(fixture));
        const Vec3 behind = i ? (Vec3){ 32, 30.5f, 0 } : (Vec3){ 31.2f, 32, 0 };
        const Vec3 along = i ? (Vec3){ 0.2f, 0, 0 } : (Vec3){ 0, 1, 0 };
        for (float side = -1; side < 2; side += 2) {
            CHECK(lit_at(fixture, vec3_add(behind, vec3_scale(along, 0.7f * side))) < 0.05f);
            CHECK(lit_at(fixture, vec3_add(behind, vec3_scale(along, side * (i ? 1.5f : 1.1f)))) >
                  0.95f);
        }
    }
}

/* light 30 degrees high: what is highest of her throws its shadow far from the rest of her */
TEST_F(Field, hers_shades_the_ground_from_the_sole_to_the_crown) {
    look_down(fixture, (Vec2){ 27, 36 }, 0.05f);
    light_from(fixture, 30, 90);
    for (int32_t i = 0; i < 2; i++) {
        const Vec3 at = { 32, 32, i ? 1.6f : 0.1f };
        shadow_add_rod(fixture->shadows, at, 0.1f, at, 0.1f);
    }
    shadow_end_hero(fixture->shadows);
    REQUIRE(draw(fixture));
    CHECK(lit_at(fixture, (Vec3){ 32 - 1.6f / tanf(30 * DEG), 32, 0 }) < 0.1f);
    CHECK(lit_at(fixture, (Vec3){ 32 - 0.1f / tanf(30 * DEG), 32, 0 }) < 0.1f);
    CHECK_NEAR(lit_at(fixture, (Vec3){ 32 - 0.85f / tanf(30 * DEG), 32, 0 }), 1, 0.02f);
}

/* five frames of the game's sun at a time: the edge of the shadow draws back over a place, it does
 * not tremble */
TEST_F(Field, edge_of_a_ridge_moves_evenly_with_the_sun) {
    float most = 0, back = 0, first = 0, last = 0;
    raise_ridge(fixture);
    look_down(fixture, (Vec2){ 16, 36 }, 0.05f);
    for (int32_t i = 0; i < 100; i++) {
        light_from(fixture, 29.2f + 0.02f * (float)i, 270);
        REQUIRE(draw(fixture));
        const float now = lit_at(fixture, (Vec3){ 26.9f, 32, 0 });
        first = i > 0 ? first : now;
        most = fmaxf(most, i > 0 ? now - last : 0);
        back = fmaxf(back, i > 0 ? last - now : 0);
        last = now;
    }
    CHECK(first < 0.05f);
    CHECK(last > 0.95f);
    CHECK(most < 0.06f);
    CHECK(back < 0.01f);
}

/* or the shadow would crawl over the ground when the camera moves */
TEST_F(Field, scrolling_by_whole_cells_changes_no_cell_of_the_ground) {
    light_from(fixture, 23, 247);
    add_post(fixture, (Vec2){ 32, 32 }, 0.3f, 2);
    look_down(fixture, (Vec2){ 30, 34 }, 0.03125f);
    REQUIRE(draw(fixture));
    memcpy(before, pixels, sizeof before);
    look_down(fixture, (Vec2){ 30 + 3 * 0.0625f, 34 }, 0.03125f); /* three world cells east */
    REQUIRE(draw(fixture));
    int32_t changed = 0;
    for (int32_t y = 0; y < FB_H; y++) {
        for (int32_t x = 0; x < FB_W - 3 * CELL_W; x++) {
            const int32_t was = before[(y * FB_W + x + 3 * CELL_W) * 3];
            changed += abs(was - pixels[(y * FB_W + x) * 3]) > 1; /* 1: the last bits of a float */
        }
    }
    CHECK_INT(changed, 0);
}

/* by a tenth of a cell a frame no cell jumps: this is what would flicker */
TEST_F(Field, slow_caster_changes_every_cell_a_little_at_a_time) {
    float most = 0, last = 1;
    for (int32_t i = 0; i < 60; i++) {
        look_down(fixture, (Vec2){ 30, 34 }, 0.03125f);
        light_from(fixture, 45, 270);
        shadow_add_rod(fixture->shadows, (Vec3){ 31, 32 + (float)i * 0.003125f, 1 }, 0.05f,
                       (Vec3){ 31.5f, 32 + (float)i * 0.003125f, 1 }, 0.05f);
        REQUIRE(draw(fixture));
        const float now = lit_at(fixture, (Vec3){ 32.25f, 32.1f, 0 });
        most = fmaxf(most, i > 0 ? fabsf(now - last) : 0);
        last = now;
    }
    CHECK(most > 0.02f);
    CHECK(most < 0.12f);
}

TEST_F(Field, shadow_leaves_the_part_of_the_light_that_the_grade_says) {
    look_down(fixture, (Vec2){ 24, 36 }, 0.05f);
    light_from(fixture, 90, 0);
    add_post(fixture, (Vec2){ 32, 32 }, 1, 2);
    fixture->grade.shade = (Rgbf){ 0.25f, 0.5f, 1 };
    REQUIRE(draw(fixture));
    const Rgb open = pixel_at(fixture, (Vec3){ 28, 32, 0 });
    const Rgb shaded = pixel_at(fixture, (Vec3){ 32, 32, 0 });
    CHECK_INT(open.r, 187);
    CHECK_INT(shaded.b, open.b);
    CHECK_NEAR(shaded.r, open.r * powf(0.25f, 1 / 2.2f), 2);
    CHECK_NEAR(shaded.g, open.g * powf(0.5f, 1 / 2.2f), 2);
    fixture->grade.colour = 0; /* by night all three are what the rods make of them */
    REQUIRE(draw(fixture));
    const Rgb by_night = pixel_at(fixture, (Vec3){ 28, 32, 0 });
    const Rgb shaded_by_night = pixel_at(fixture, (Vec3){ 32, 32, 0 });
    const float left = powf(0.033f * 0.25f + 0.765f * 0.5f + 0.202f, 1 / 2.2f);
    CHECK_NEAR(shaded_by_night.r, by_night.r * left, 2);
    CHECK_NEAR(shaded_by_night.b, by_night.b * left, 2);
    fixture->grade.colour = 1;
    fixture->shadows->on = false;
    REQUIRE(draw(fixture));
    CHECK_INT(pixel_at(fixture, (Vec3){ 32, 32, 0 }).r, open.r);
}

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

/* the ground scrolls by parts of a cell and its shadow with it */
TEST_F(Field, shadow_scrolls_with_the_ground) {
    look_down(fixture, (Vec2){ 24, 36 }, 0.05f);
    light_from(fixture, 90, 0);
    add_post(fixture, (Vec2){ 32, 32 }, 1, 2);
    REQUIRE(draw(fixture));
    const int32_t row = 80 * FINE_H + FINE_H / 2; /* y = 32 */
    const int32_t still = first_dark_px(row);
    fixture->frame.layers[0].scroll_cells = (Vec2){ 0.9f, 0 };
    REQUIRE(draw(fixture));
    CHECK_NEAR(still - first_dark_px(row), 0.9f * CELL_W, 1);
}

/* OpenGL promises 16 to a program. The panel's layer takes two more than the four here: a sampler
 * for its cells and one for its atlas. */
TEST_F(Field, picture_leaves_a_texture_unit_free) {
    PFNGLGETINTEGERVPROC get_integer;
    PFNGLGETPROGRAMIVPROC get_program;
    PFNGLGETACTIVEUNIFORMPROC get_uniform;
    find_gl("glGetIntegerv", &get_integer);
    find_gl("glGetProgramiv", &get_program);
    find_gl("glGetActiveUniform", &get_uniform);
    REQUIRE(get_integer && get_program && get_uniform);
    REQUIRE(draw(fixture)); /* its program stays in use */
    GLint program = 0, uniforms = 0;
    get_integer(GL_CURRENT_PROGRAM, &program);
    get_program((GLuint)program, GL_ACTIVE_UNIFORMS, &uniforms);
    int32_t samplers = 0;
    for (GLint i = 0; i < uniforms; i++) {
        char name[64];
        GLint size = 0;
        GLenum type = 0;
        get_uniform((GLuint)program, (GLuint)i, sizeof name, NULL, &size, &type, name);
        samplers += type == GL_SAMPLER_2D ? size : 0;
    }
    CHECK_INT(samplers, 13);
}

/* Scrolled by half a pixel, the lookups of a cell's light and of its flags lie on the border
 * between two cells for the first column and row of each. They must go the same way as its glyph's:
 * the picture is the one that a scroll a hair beside it gives. */
TEST_F(Field, scroll_by_half_a_pixel_moves_neither_shadows_nor_flags) {
    static const float HALF_PX = 0.5f, BESIDE_PX = 0.52f;
    look_down(fixture, (Vec2){ 28, 34 }, 0.025f);
    light_from(fixture, 30, 70);
    roughen_land(fixture);
    Grid *world = &fixture->out.world;
    for (int32_t with_flags = 0; with_flags < 2; with_flags++) {
        for (int32_t i = 0; with_flags && i < world->cols * world->rows; i++) {
            world->flags[i] = hash_u32((uint32_t)i) & 1 ? CELL_EMISSIVE : 0;
        }
        Vec2 *scroll = &fixture->frame.layers[0].scroll_cells;
        *scroll = (Vec2){ HALF_PX / CELL_W, HALF_PX / CELL_H };
        REQUIRE(draw(fixture));
        memcpy(before, pixels, sizeof before);
        *scroll = (Vec2){ BESIDE_PX / CELL_W, BESIDE_PX / CELL_H };
        REQUIRE(draw(fixture));
        int32_t differing = 0;
        for (size_t i = 0; i < sizeof pixels; i += 3) {
            differing += memcmp(pixels + i, before + i, 3) != 0;
        }
        printf("    %s, flags %d: %d pixels differ\n", glr_renderer_short(), with_flags, differing);
        CHECK_INT(differing, 0);
    }
}

/* every texture of the renderer, the shadows' too: in the same context there is none left */
TEST_F(Field, shutdown_leaves_no_texture_behind) {
    PFNGLISTEXTUREPROC is_texture;
    find_gl("glIsTexture", &is_texture);
    REQUIRE(is_texture != NULL);
    int32_t while_open = 0, after = 0;
    for (GLuint name = 1; name < 100; name++) {
        while_open += is_texture(name);
    }
    glr_shutdown();
    for (GLuint name = 1; name < 100; name++) {
        after += is_texture(name);
    }
    CHECK(while_open >= 14 && fixture->gl_open);
    CHECK_INT(after, 0);
}

/* her own limbs do not darken her, a wall does */
TEST_F(Field, hero_stands_in_the_shadow_of_others_and_not_in_her_own) {
    for (int32_t by_her = 0; by_her < 2; by_her++) {
        look_north(fixture, (Vec3){ 28, 32, 4 }, 0.03125f);
        light_from(fixture, 45, 180);
        fixture->shadows->focus = (Vec3){ 32, 32, 0 };
        if (by_her) {
            shadow_add_rod(fixture->shadows, (Vec3){ 32, 31, 1 }, 1, (Vec3){ 32, 31, 3 }, 1);
        }
        shadow_end_hero(fixture->shadows);
        if (!by_her) {
            shadow_add_rod(fixture->shadows, (Vec3){ 32, 31, 1 }, 1, (Vec3){ 32, 31, 3 }, 1);
        }
        /* her cells, over everything else */
        Grid *hero = &fixture->out.hero;
        for (int32_t i = 0; i < hero->cols * hero->rows; i++) {
            hero->cells[i] = cell_of('#', WHITE);
        }
        REQUIRE(draw(fixture));
        memset(hero->cells, 0, (size_t)(hero->cols * hero->rows) * sizeof hero->cells[0]);
        const float lit = lit_at(fixture, (Vec3){ 32, 32, 1 });
        CHECK(by_her ? lit > 0.98f : lit < 0.02f);
    }
}

static bool field_setup(Field *fixture) {
    if (!hidden_gl_display_available()) {
        test_skip(TEST_SITE("no display for the hidden GL window"));
        return false;
    }
    if (!make_solid(&fixture->world, CELL_W, CELL_H) ||
        !make_solid(&fixture->fine, FINE_W, FINE_H) ||
        !make_solid(&fixture->hero, CELL_W / HERO_SCALE, CELL_H / HERO_SCALE) ||
        !view_out_init(&fixture->out, COLS - 1, ROWS - 1)) {
        return false;
    }
    Grid *world = &fixture->out.world;
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        world->cells[i] = cell_of('#', WHITE);
        world->depth_m[i] = 0;
    }
    memset(land_m, 0, sizeof land_m);
    fixture->shadows = &fixture->out.shadows;
    fixture->shadows->posts_m = land_m;
    fixture->shadows->posts_x = fixture->shadows->posts_y = LAND_POSTS;
    fixture->grade = (GlrGrade){ .light = { 1, 1, 1 }, .colour = 1 };
    fixture->path = test_tmp_path("shadow.ppm");
    view_out_push_layers(&fixture->out,
                         (ViewAtlases){ &fixture->world, &fixture->fine, &fixture->hero },
                         &fixture->frame);
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &fixture->frame);
    return fixture->gl_open;
}

static void field_teardown(Field *fixture) {
    if (fixture->gl_open) {
        hidden_gl_close();
    }
    view_out_free(&fixture->out);
    atlas_free(&fixture->world);
    atlas_free(&fixture->fine);
    atlas_free(&fixture->hero);
}

static bool make_solid(Atlas *atlas, int32_t cell_w, int32_t cell_h) {
    if (!atlas_init(atlas, cell_w, cell_h)) {
        return false;
    }
    const size_t glyph_px = (size_t)cell_w * (size_t)cell_h;
    memset(atlas->bits + (size_t)('#' - GLYPH_FIRST) * glyph_px, SOLID, glyph_px);
    return true;
}

/* straight down on level ground, every figure cell a square of cell_m */
static void look_down(Field *field, Vec2 west_north, float cell_m) {
    Shadows *s = field->shadows;
    s->corner = (Vec3){ west_north.x, west_north.y, 0 };
    s->per_col = (Vec3){ cell_m, 0, 0 };
    s->per_row = (Vec3){ 0, -cell_m, 0 };
    s->per_depth = (Vec3){ 0, 0, -1 };
    s->cell_m = cell_m;
    s->is_cut = false;
}

/* the side view on the upright plane through the corner, where the ground is cut */
static void look_north(Field *field, Vec3 west_top, float cell_m) {
    Shadows *s = field->shadows;
    s->corner = west_top;
    s->per_col = (Vec3){ cell_m, 0, 0 };
    s->per_row = (Vec3){ 0, 0, -cell_m };
    s->per_depth = (Vec3){ 0, 1, 0 };
    s->cell_m = cell_m;
    s->focus = west_top;
    s->is_cut = true;
}

/* azimuth from north to east; nothing is in its way yet */
static void light_from(Field *field, float altitude_deg, float azimuth_deg) {
    const float level = cosf(altitude_deg * DEG);
    field->shadows->to_light = (Vec3){ level * sinf(azimuth_deg * DEG),
                                       level * cosf(azimuth_deg * DEG), sinf(altitude_deg * DEG) };
    field->shadows->on = true;
    field->shadows->count = field->shadows->hero_count = 0;
}

static void add_post(Field *field, Vec2 at, float radius_m, float height_m) {
    const Shape post = shape_post((Vec3){ at.x, at.y, 0 }, radius_m, height_m);
    shadow_add_shape(field->shadows, &post);
}

/* 4 m high along x = 20, and level ground from 2 m beside it */
static void raise_ridge(Field *field) {
    for (int32_t y = 0; y < LAND_POSTS; y++) {
        land_m[y * LAND_POSTS + 20] = 4;
        land_m[y * LAND_POSTS + 19] = land_m[y * LAND_POSTS + 21] = 2;
    }
    field->shadows->posts_hash++;
    field->shadows->highest_m = 4;
}

/* waves of 0.5 m, the way worn hills are rough */
static void roughen_land(Field *field) {
    for (int32_t y = 0; y < LAND_POSTS; y++) {
        for (int32_t x = 0; x < LAND_POSTS; x++) {
            land_m[y * LAND_POSTS + x] = 2 * noise2((float)x * 0.23f, (float)y * 0.23f, 1);
        }
    }
    field->shadows->posts_hash++;
    field->shadows->highest_m = 2;
}

static bool draw(Field *field) {
    field->frame.lit = true;
    field->frame.grade = field->grade;
    glr_draw(&field->frame);
    if (!glr_read_ppm(field->path)) {
        return false;
    }
    FILE *f = fopen(field->path, "rb");
    if (!f) {
        return false;
    }
    const bool ok = fseek(f, -(long)sizeof pixels, SEEK_END) == 0 &&
                    fread(pixels, 1, sizeof pixels, f) == sizeof pixels;
    fclose(f);
    return ok;
}

/* the middle of the figure cell that shows the place; black outside the picture */
static Rgb pixel_at(const Field *field, Vec3 at) {
    const Shadows *s = field->shadows;
    const Vec3 from = vec3_sub(at, s->corner);
    const int32_t col = (int32_t)(vec3_dot(from, s->per_col) / vec3_dot(s->per_col, s->per_col));
    const int32_t row = (int32_t)(vec3_dot(from, s->per_row) / vec3_dot(s->per_row, s->per_row));
    if (col < 0 || row < 0 || col >= FB_W / FINE_W || row >= FB_H / FINE_H) {
        return (Rgb){ 0, 0, 0 };
    }
    return cell_pixel((CellPos){ col, row });
}

/* ISO C has no cast from an address to a function */
static void find_gl(const char *name, void *out_function) {
    void *const found = platform_gl_proc(name);
    memcpy(out_function, &found, sizeof found);
}

/* the middle of a cell of the figure grid */
static Rgb cell_pixel(CellPos cell) {
    const uint8_t *p =
        &pixels[((cell.row * FINE_H + FINE_H / 2) * FB_W + cell.col * FINE_W + FINE_W / 2) * 3];
    return (Rgb){ p[0], p[1], p[2] };
}

/* in a row of pixels, from the left; FB_W: none is */
static int32_t first_dark_px(int32_t row) {
    int32_t x = 0;
    while (x < FB_W && pixels[(row * FB_W + x) * 3] > 90) {
        x++;
    }
    return x;
}

static float lit_at(const Field *field, Vec3 at) {
    return lit_of(pixel_at(field, at));
}

/* undoes the display curve and the roll-off x (1 + x / 64) / (1 + x) of white in light x = 1 */
static float lit_of(Rgb pixel) {
    return powf((float)pixel.g / 255, 2.2f) / (65.0f / 128);
}

/* how far along the steps so much of the light first arrives; -1: nowhere in 2000 steps */
static float where_lit(const Field *field, Vec3 from, Vec3 step, float part) {
    for (int32_t i = 0; i < 2000; i++) {
        if (lit_at(field, vec3_add(from, vec3_scale(step, (float)i))) >= part) {
            return (float)i * vec3_len(step);
        }
    }
    return -1;
}
