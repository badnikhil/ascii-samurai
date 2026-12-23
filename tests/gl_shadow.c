/* What the shadow pass draws, read back from the picture: white paper in every cell, light 1, and
 * nothing left in a shadow, so that a cell's brightness is the part of the light that gets there.
 */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "glr.h"
#include "hidden_gl.h"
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
static bool draw(Field *field);
static Rgb pixel_at(const Field *field, Vec3 at);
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
            CHECK_NEAR(seen_m + 0.3f, long_m + POST_RADIUS_M, 0.1f);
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
    CHECK_NEAR(shaded.r, 255 * powf(0.25f * (1 + 0.25f / 64) / 1.25f, 1 / 2.2f), 2);
    CHECK_NEAR(shaded.g, 255 * powf(0.5f * (1 + 0.5f / 64) / 1.5f, 1 / 2.2f), 2);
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
    const uint8_t *p =
        &pixels[((row * FINE_H + FINE_H / 2) * FB_W + col * FINE_W + FINE_W / 2) * 3];
    return (Rgb){ p[0], p[1], p[2] };
}

/* undoes the display curve and the roll-off x (1 + x / 64) / (1 + x) of white in light x */
static float lit_at(const Field *field, Vec3 at) {
    const float shown = powf((float)pixel_at(field, at).g / 255, 2.2f);
    const float b = 1 - shown;
    return 32 * (sqrtf(b * b + shown / 16) - b);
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
