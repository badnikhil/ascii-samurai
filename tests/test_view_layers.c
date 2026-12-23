#include "check.h"

#include "view_layers.h"

#define SCREEN_COLS 8
#define SCREEN_ROWS 4

typedef struct {
    ViewOut out;
    Atlas world_atlas, fine_atlas; /* never read here: only their addresses are passed on */
    GlrFrame frame;
} Layers;

static const Vec2 SCROLL = { 0.25f, 0.75f }, HERO_SCROLL = { 0.5f, 0.125f };

static bool layers_setup(Layers *fixture);
static void layers_teardown(Layers *fixture);

FIXTURE(Layers, layers_setup, layers_teardown)

TEST_F(Layers, world_is_at_the_bottom_the_figures_over_it_and_the_hero_on_top) {
    CHECK_INT(fixture->frame.count, 3);
    CHECK(fixture->frame.layers[0].grid == &fixture->out.world);
    CHECK(fixture->frame.layers[0].atlas == &fixture->world_atlas);
    CHECK(fixture->frame.layers[1].grid == &fixture->out.fine);
    CHECK(fixture->frame.layers[1].atlas == &fixture->fine_atlas);
    CHECK(fixture->frame.layers[2].grid == &fixture->out.hero);
    CHECK(fixture->frame.layers[2].atlas == &fixture->fine_atlas);
}

TEST_F(Layers, world_layer_scrolls_by_the_view_scroll) {
    CHECK_NEAR(fixture->frame.layers[0].scroll_cells.x, SCROLL.x, 0.0);
    CHECK_NEAR(fixture->frame.layers[0].scroll_cells.y, SCROLL.y, 0.0);
}

/* a figure cell is FINE_SCALE times smaller, so the same pixels are FINE_SCALE times the cells */
TEST_F(Layers, figure_layers_scroll_by_the_same_distance_in_its_smaller_cells) {
    CHECK_NEAR(fixture->frame.layers[1].scroll_cells.x, SCROLL.x * FINE_SCALE, 0.0);
    CHECK_NEAR(fixture->frame.layers[1].scroll_cells.y, SCROLL.y * FINE_SCALE, 0.0);
    CHECK_NEAR(fixture->frame.layers[2].scroll_cells.x, HERO_SCROLL.x * FINE_SCALE, 0.0);
    CHECK_NEAR(fixture->frame.layers[2].scroll_cells.y, HERO_SCROLL.y * FINE_SCALE, 0.0);
}

TEST_F(Layers, no_view_layer_is_an_overlay) {
    CHECK(!fixture->frame.layers[0].overlay);
    CHECK(!fixture->frame.layers[1].overlay);
    CHECK(!fixture->frame.layers[2].overlay);
}

static bool layers_setup(Layers *fixture) {
    if (!view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    fixture->out.scroll = SCROLL;
    fixture->out.hero_scroll = HERO_SCROLL;
    ViewAtlases atlases = { &fixture->world_atlas, &fixture->fine_atlas };
    view_out_push_layers(&fixture->out, atlases, &fixture->frame);
    return true;
}

static void layers_teardown(Layers *fixture) {
    view_out_free(&fixture->out);
}
