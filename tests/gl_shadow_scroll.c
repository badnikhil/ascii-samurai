#include <math.h>
#include <stdio.h>
#include <string.h>

#include "check.h"

#include "glr.h"
#include "hash.h"
#include "shadow_fixture.h"

static int32_t first_dark_px(int32_t row);

static uint8_t before[FB_W * FB_H * 3];

FIXTURE(Field, field_setup, field_teardown)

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

/* in a row of pixels, from the left; FB_W: none is */
static int32_t first_dark_px(int32_t row) {
    int32_t x = 0;
    while (x < FB_W && pixels[(row * FB_W + x) * 3] > 90) {
        x++;
    }
    return x;
}
