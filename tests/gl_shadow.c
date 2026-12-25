/* What the shadow pass draws, read back from the picture: white paper in every cell, light 1, and
 * nothing left in a shadow, so that a cell's brightness is the part of the light that gets there.
 */
#include <GL/glcorearb.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "glr.h"
#include "shadow_fixture.h"

#define POST_RADIUS_M 0.1f

static void raise_ridge(Field *field);
static void find_gl(const char *name, void *out_function);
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

/* 4 m high along x = 20, and level ground from 2 m beside it */
static void raise_ridge(Field *field) {
    for (int32_t y = 0; y < LAND_POSTS; y++) {
        land_m[y * LAND_POSTS + 20] = 4;
        land_m[y * LAND_POSTS + 19] = land_m[y * LAND_POSTS + 21] = 2;
    }
    field->shadows->posts_hash++;
    field->shadows->highest_m = 4;
}

/* ISO C has no cast from an address to a function */
static void find_gl(const char *name, void *out_function) {
    void *const found = platform_gl_proc(name);
    memcpy(out_function, &found, sizeof found);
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
