#include <stdio.h>

#include "check.h"

#include "glr.h"
#include "glr_fixture.h"
#include "hidden_gl.h"
#include "sky_view.h"
#include "view.h"

/* half a cell to the right and a quarter down, so the glyph lies over four cells */
#define SKY_COL (INK_COL + 0.5f)
#define SKY_ROW (INK_ROW + 0.25f)

static const PixelRect SKY_GLYPH = { INK_COL * CELL_W + 3, INK_ROW * CELL_H + 3,
                                     (INK_COL + 1) * CELL_W + 3, (INK_ROW + 1) * CELL_H + 3 };

/* The sky of these tests: the horizon after two of the three rows, red light 0.05 (64 of 255) all
 * over, no patch anywhere. */
#define HORIZON_PX 24
#define RED_LIGHT 64

static const PixelRect SKY_ABOVE = { 0, 0, FB_W, HORIZON_PX };

static const PixelRect SKY_BELOW = { 0, HORIZON_PX, FB_W, FB_H };

static const PixelRect PATCH_CELL = { 4 * FINE_W + 1, FINE_H, 5 * FINE_W + 1, 2 * FINE_H };

FIXTURE(Picture, picture_setup, picture_teardown)

/* linear 0.05 rolls off to 0.0477, 64 of 255; '.' has no ink in the test's atlas */
TEST_F(Picture, sky_shows_through_thin_cells_and_not_through_solid_ones) {
    static const Rgbf RED_64 = { 0.05f, 0, 0 }, GREEN_64 = { 0, 0.05f, 0 };
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .air = RED_64, .matter = GREEN_64, .colour = 1 };
    const FlaggedCell earth = { cell_of('.', WHITE), CELL_SOLID };
    const CellPos blade = { 0, 0 }, ground = { INK_COL, INK_ROW };
    grid_put_depth(&fixture->out.world, blade, 1, cell_of('.', WHITE));
    grid_put_flagged(&fixture->out.world, ground, 1, earth);
    Rgb thin, empty, solid;
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 0, CELL_W, CELL_H }, &thin));
    REQUIRE(render_and_read(fixture, (PixelRect){ CELL_W, 0, 2 * CELL_W, CELL_H }, &empty));
    REQUIRE(render_and_read(fixture, INK_CELL, &solid));
    CHECK_NEAR(thin.r, 64, 1);
    CHECK_NEAR(thin.g, 0, 1);
    CHECK_NEAR(empty.r, 64, 1);
    CHECK_NEAR(solid.r, 0, 1);
    CHECK_NEAR(solid.g, 64, 1);
}

TEST_F(Picture, sky_glyph_begins_at_any_pixel_and_does_not_scroll) {
    fixture->out.scroll = (Vec2){ 0.5f, 0.5f };
    sky_put(&fixture->out.sky, (ScreenPos){ SKY_COL, SKY_ROW, 1 }, cell_of('#', INK));
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ INK, SKY_GLYPH }, &count));
    CHECK_INT(count.inside, CELL_PX);
    CHECK_INT(count.lit, CELL_PX);
}

/* each is kept in another cell, and must look as if it were in its own */
TEST_F(Picture, four_sky_glyphs_of_one_cell_all_show) {
    static const Rgb THIRD = { 0, 0, 255 }, FOURTH = { 0, 255, 0 };
    Grid *sky = &fixture->out.sky;
    PixelCount count;
    sky_put(sky, (ScreenPos){ INK_COL, INK_ROW, 1 }, cell_of('#', INK));
    sky_put(sky, (ScreenPos){ SKY_COL, INK_ROW, 1 }, cell_of('#', FINE_INK));
    const PixelRect right = { INK_CELL.x0 + 3, INK_CELL.y0, INK_CELL.x1 + 3, INK_CELL.y1 };
    REQUIRE(render_and_count(fixture, (Probe){ FINE_INK, right }, &count));
    CHECK_INT(count.inside, CELL_PX);
    CHECK_INT(count.lit, CELL_PX + 3 * CELL_H); /* they share half */
    sky_put(sky, (ScreenPos){ INK_COL, INK_ROW + 0.75f, 1 }, cell_of('#', THIRD));
    const PixelRect low = { INK_CELL.x0, INK_CELL.y0 + 9, INK_CELL.x1, INK_CELL.y1 + 9 };
    REQUIRE(render_and_count(fixture, (Probe){ THIRD, low }, &count));
    CHECK_INT(count.inside, CELL_PX - 6 * 3); /* its first 3 rows are mixed with the others */
    CHECK_INT(count.outside, 0);
    sky_put(sky, (ScreenPos){ SKY_COL, INK_ROW + 0.75f, 1 }, cell_of('#', FOURTH));
    const PixelRect low_right = { low.x0 + 3, low.y0, low.x1 + 3, low.y1 };
    REQUIRE(render_and_count(fixture, (Probe){ FOURTH, low_right }, &count));
    CHECK_INT(count.inside, 3 * 9); /* alone in the right half below the second */
    CHECK_INT(count.outside, 0);
}

TEST_F(Picture, sky_glyph_adds_its_light_to_the_air) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .air = { 0.2f, 0.2f, 0.2f }, .colour = 1 };
    Rgb air, glyph;
    REQUIRE(render_and_read(fixture, SKY_GLYPH, &air));
    sky_put(&fixture->out.sky, (ScreenPos){ SKY_COL, SKY_ROW, 1 }, cell_of('#', INK));
    REQUIRE(render_and_read(fixture, SKY_GLYPH, &glyph));
    CHECK(air.r > 50);
    CHECK_NEAR(glyph.r - air.r, INK.r, 1);
    CHECK_NEAR(glyph.g - air.g, INK.g, 1);
    CHECK_NEAR(glyph.b - air.b, INK.b, 1);
}

/* earth fills the left of the glyph with a cell that has no ink, a figure inks a part of the rest
 */
TEST_F(Picture, sky_glyph_is_hidden_by_solid_cells_and_by_ink) {
    sky_put(&fixture->out.sky, (ScreenPos){ SKY_COL, SKY_ROW, 1 }, cell_of('#', INK));
    const CellPos earth = { INK_COL, INK_ROW };
    const CellPos figure = { (INK_COL + 1) * FINE_SCALE, INK_ROW * FINE_SCALE + 1 };
    grid_put_flagged(&fixture->out.world, earth, 0, (FlaggedCell){ cell_of(' ', INK), CELL_SOLID });
    grid_put(&fixture->out.fine, figure, cell_of('#', FINE_INK));
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ INK, SKY_GLYPH }, &count));
    CHECK_INT(count.inside, CELL_PX - 3 * 9 - 3 * 6);
    CHECK_INT(count.outside, 0);
    REQUIRE(render_and_count(fixture, (Probe){ FINE_INK, SKY_GLYPH }, &count));
    CHECK_INT(count.inside + count.outside, FINE_PX); /* the figure keeps its own colour */
}

/* a cell of hers without ink where she is solid: no star may be seen in the gaps of her glyphs */
TEST_F(Picture, no_star_shines_through_the_hero) {
    sky_put(&fixture->out.sky, (ScreenPos){ INK_COL, INK_ROW, 1 }, cell_of('#', INK));
    const CellPos hers = { INK_COL * HERO_SCALE, INK_ROW * HERO_SCALE };
    grid_put_flagged(&fixture->out.hero, hers, 0, (FlaggedCell){ cell_of(' ', INK), CELL_SOLID });
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ INK, INK_CELL }, &count));
    CHECK_INT(count.lit, CELL_PX - HERO_W * HERO_H);
}

static void open_sky(Picture *fixture) {
    fixture->lit = true;
    fixture->grade = (GlrGrade){ .air = { 0.05f, 0.05f, 0.05f }, .colour = 1 };
    SkyAir *air = &fixture->out.air;
    air->horizon = (float)HORIZON_PX / FB_H;
    for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
        for (int32_t row = 0; row < SKY_AIR_ROWS; row++) {
            air->light[row][col] = (Rgbf){ 1, 0, 0 };
        }
        for (int32_t row = 0; row < SKY_PATCH_ROWS; row++) {
            air->patches[row][col] = SKY_PATCH_EMPTY;
        }
    }
}

/* the renderer takes its atlases once, when it opens */
static bool reopen_with_new_atlas(Picture *fixture) {
    hidden_gl_close();
    const GlrFrame layout = picture_frame(fixture);
    fixture->gl_open = hidden_gl_open((FramebufferSize){ FB_W, FB_H }, &layout);
    return fixture->gl_open;
}

/* one cell of a patch in full light, with its corner at a figure cell and a third */
static void put_patch_cell(Picture *fixture, int32_t patch, Rgbf light) {
    fixture->out.air.patches[0][patch * SKY_PATCH_COLS] = light;
    fixture->out.air.patch_at[patch] = (Vec2){ 4 + 1.0f / 3, 1 };
}

TEST_F(Picture, colours_of_the_air_blend_from_its_corners) {
    open_sky(fixture);
    Rgbf(*light)[SKY_AIR_COLS] = fixture->out.air.light;
    for (int32_t row = 0; row < SKY_AIR_ROWS; row++) {
        for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
            const float right = (float)col / (SKY_AIR_COLS - 1);
            const float down = (float)row / (SKY_AIR_ROWS - 1);
            light[row][col] = (Rgbf){ right, down, 1 };
        }
    }
    Rgb left, right, top, bottom;
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 0, 1, HORIZON_PX }, &left));
    REQUIRE(render_and_read(fixture, (PixelRect){ FB_W - 1, 0, FB_W, HORIZON_PX }, &right));
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 0, FB_W, 1 }, &top));
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, HORIZON_PX - 1, FB_W, HORIZON_PX }, &bottom));
    CHECK(left.r < 12);
    CHECK_NEAR(right.r, 64, 1);
    CHECK(top.g < 15);
    CHECK_NEAR(bottom.g, 63, 1);
    CHECK_NEAR(left.b, 64, 1);
}

/* The horizon's own colour goes on below it. The sea shows the sky upside down, and takes 0.42,
 * 0.55 and 0.62 of red, green and blue: 0.021, 0.0275 and 0.031 roll off to 43.7, 49.2 and 51.9. */
TEST_F(Picture, sea_below_the_horizon_mirrors_the_sky) {
    open_sky(fixture);
    for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
        for (int32_t row = SKY_AIR_ROWS * 3 / 4; row < SKY_AIR_ROWS; row++) {
            fixture->out.air.light[row][col] = (Rgbf){ 1, 1, 1 }; /* low in the sky */
        }
    }
    Rgb haze, sea, far_down;
    const PixelRect near = { 0, HORIZON_PX, FB_W, HORIZON_PX + 4 };
    REQUIRE(render_and_read(fixture, near, &haze));
    CHECK_NEAR(haze.g, 64, 1);
    fixture->out.air.sea = true;
    REQUIRE(render_and_read(fixture, near, &sea));
    CHECK_NEAR(sea.r, 43.2, 1);
    CHECK_NEAR(sea.g, 48.7, 1);
    CHECK_NEAR(sea.b, 51.4, 1);
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, FB_H - 3, FB_W, FB_H }, &far_down));
    CHECK(far_down.r > 30 && far_down.g < 5);
}

/* the first pixel's middle lies two thirds of the way from the first point of the net, black, to
 * the second: 0.05 * 2 / 3 rolls off to 0.0323, 53.5 of 255 */
TEST_F(Picture, colours_of_the_air_are_blended_between_the_points_of_the_net) {
    open_sky(fixture);
    for (int32_t row = 0; row < SKY_AIR_ROWS; row++) {
        fixture->out.air.light[row][0] = (Rgbf){ 0, 0, 0 };
    }
    Rgb seen;
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 0, 1, HORIZON_PX }, &seen));
    CHECK_NEAR(seen.r, 53, 1.5);
}

/* '.', which some of the cells have, is a full cell here */
TEST_F(Picture, glyphs_of_the_sky_stand_out_by_their_grain_above_the_horizon_only) {
    make_glyph_solid(&fixture->world, '.');
    REQUIRE(reopen_with_new_atlas(fixture));
    open_sky(fixture);
    Rgb plain, grainy, below;
    REQUIRE(render_and_read(fixture, SKY_ABOVE, &plain));
    fixture->out.air.grain = 1;
    REQUIRE(render_and_read(fixture, SKY_ABOVE, &grainy));
    REQUIRE(render_and_read(fixture, SKY_BELOW, &below));
    CHECK_NEAR(plain.r, RED_LIGHT, 1);
    CHECK(grainy.r > RED_LIGHT + 2);
    CHECK_INT(grainy.g, 0);
    CHECK_NEAR(below.r, RED_LIGHT, 1);
}

TEST_F(Picture, far_sea_has_waves) {
    open_sky(fixture);
    fixture->out.air.sea = true;
    Rgb calm, waves;
    REQUIRE(render_and_read(fixture, SKY_BELOW, &calm));
    make_glyph_solid(&fixture->world, '~');
    make_glyph_solid(&fixture->world, '-');
    make_glyph_solid(&fixture->world, '_');
    REQUIRE(reopen_with_new_atlas(fixture));
    REQUIRE(render_and_read(fixture, SKY_BELOW, &waves));
    CHECK(waves.r > calm.r);
}

TEST_F(Picture, view_without_a_sky_shows_nothing_of_the_last_one) {
    open_sky(fixture);
    const PixelRect all = { 0, 0, FB_W, FB_H };
    Rgb sky, none;
    REQUIRE(render_and_read(fixture, all, &sky));
    CHECK_NEAR(sky.g, 0, 1);
    fixture->out.air.horizon = 0;
    REQUIRE(render_and_read(fixture, all, &none));
    CHECK_NEAR(none.r, 64, 1);
    CHECK_NEAR(none.g, 64, 1);
}

/* From pixel row 18 to 30, over the horizon at 24. Its colour is three quarters of the matter,
 * tinted, and a quarter of the horizon's red light: 0.0365, 0.0375 and 0.0225 roll off
 * to 55.7, 56.4 and 45.0. */
TEST_F(Picture, far_land_hides_the_sky_the_sea_and_all_in_them) {
    open_sky(fixture);
    fixture->grade.matter = (Rgbf){ 0.04f, 0.04f, 0.04f };
    fixture->out.air.sea = true;
    for (int32_t col = 0; col < SKY_AIR_COLS; col++) {
        fixture->out.air.far_land[col] = (Rgbf){ 18.0f / FB_H, 30.0f / FB_H, 0 };
    }
    sky_put(&fixture->out.sky, (ScreenPos){ 2, 1, 1 }, cell_of('#', INK)); /* rows 12 to 23 */
    put_patch_cell(fixture, 0, (Rgbf){ 1, 1, 1 });
    fixture->out.air.patch_at[0] = (Vec2){ 12, 3 }; /* rows 18 to 23 */
    Rgb land, star, over, under;
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 18, FB_W, 30 }, &land));
    CHECK_NEAR(land.r, 55.2, 1);
    CHECK_NEAR(land.g, 55.9, 1);
    CHECK_NEAR(land.b, 44.5, 1);
    REQUIRE(render_and_read(fixture, (PixelRect){ 12, 12, 18, 18 }, &star));
    CHECK_NEAR(star.b, INK.b, 1);
    REQUIRE(render_and_read(fixture, (PixelRect){ 30, 16, FB_W, 18 }, &over));
    CHECK_NEAR(over.r, RED_LIGHT, 1);
    CHECK_NEAR(over.g, 0, 1);
    REQUIRE(render_and_read(fixture, (PixelRect){ 0, 30, FB_W, 32 }, &under));
    CHECK_NEAR(under.g, 0, 1);
}

TEST_F(Picture, patch_of_the_sky_covers_stars_and_later_patches) {
    open_sky(fixture);
    static const Rgbf GREEN = { 0, 1, 0 }, BLUE = { 0, 0, 1 };
    sky_put(&fixture->out.sky, (ScreenPos){ 2, 0, 1 }, cell_of('#', INK));
    sky_put(&fixture->out.sky, (ScreenPos){ 2, 1, 1 }, cell_of('#', INK));
    Rgb star, covered;
    REQUIRE(render_and_read(fixture, PATCH_CELL, &star));
    CHECK_NEAR(star.b, INK.b, 1);
    put_patch_cell(fixture, 1, BLUE);
    REQUIRE(render_and_read(fixture, PATCH_CELL, &covered));
    CHECK_NEAR(covered.r, RED_LIGHT, 1); /* the air shines in front of it */
    CHECK_INT(covered.b, 255);
    put_patch_cell(fixture, 0, GREEN);
    REQUIRE(render_and_read(fixture, PATCH_CELL, &covered));
    CHECK_INT(covered.g, 255);
    CHECK_INT(covered.b, 0);
    put_patch_cell(fixture, 0, (Rgbf){ 0, 0, 0 }); /* the dark part of the moon */
    REQUIRE(render_and_read(fixture, PATCH_CELL, &covered));
    CHECK_NEAR(covered.r, RED_LIGHT, 1);
    CHECK_INT(covered.b, 0);
}

/* to the pixel, and only its own cell */
TEST_F(Picture, patch_of_the_sky_stands_at_any_pixel) {
    open_sky(fixture);
    static const Rgb WHITE_CELL = { 255, 255, 255 };
    put_patch_cell(fixture, 1, (Rgbf){ 1, 1, 1 });
    PixelCount count;
    REQUIRE(render_and_count(fixture, (Probe){ WHITE_CELL, PATCH_CELL }, &count));
    CHECK_INT(count.inside, FINE_PX);
    CHECK_INT(count.outside, 0);
}

TEST_F(Picture, horizon_and_solid_cells_and_ink_hide_a_patch) {
    open_sky(fixture);
    static const Rgb WHITE_CELL = { 255, 255, 255 };
    const PixelRect all = { 0, 0, FB_W, FB_H };
    PixelCount count;
    for (int32_t col = 0; col < SKY_PATCH_COLS; col++) {
        for (int32_t row = 0; row < SKY_PATCH_ROWS; row++) {
            fixture->out.air.patches[row][col] = (Rgbf){ 1, 1, 1 };
        }
    }
    REQUIRE(render_and_count(fixture, (Probe){ WHITE_CELL, SKY_ABOVE }, &count));
    CHECK_INT(count.inside, FB_W * HORIZON_PX);
    CHECK_INT(count.outside, 0);
    grid_put_flagged(&fixture->out.world, (CellPos){ 0, 0 }, 0,
                     (FlaggedCell){ cell_of(' ', INK), CELL_SOLID });
    grid_put(&fixture->out.world, (CellPos){ 1, 0 }, cell_of('#', INK));
    REQUIRE(render_and_count(fixture, (Probe){ WHITE_CELL, all }, &count));
    CHECK_INT(count.inside, FB_W * HORIZON_PX - 2 * CELL_PX);
}
