#include "check.h"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include "view_layers.h"

#define SCREEN_COLS 8
#define SCREEN_ROWS 4

typedef struct {
    ViewOut out;
    Atlas world_atlas, fine_atlas; /* never read here: only their addresses are passed on */
    GlrFrame frame;
} Layers;

static const Vec2 SCROLL = { 0.25f, 0.75f };

static bool layers_setup(Layers *fixture);
static void layers_teardown(Layers *fixture);

FIXTURE(Layers, layers_setup, layers_teardown)

TEST_F(Layers, world_grid_is_the_bottom_layer_and_the_figure_grid_is_over_it) {
    CHECK_INT(fixture->frame.count, 3);
    CHECK(fixture->frame.layers[0].grid == &fixture->out.world);
    CHECK(fixture->frame.layers[0].atlas == &fixture->world_atlas);
    CHECK(fixture->frame.layers[1].grid == &fixture->out.fine);
    CHECK(fixture->frame.layers[1].atlas == &fixture->fine_atlas);
}

TEST_F(Layers, world_layer_scrolls_by_the_view_scroll) {
    CHECK_NEAR(fixture->frame.layers[0].scroll_cells.x, SCROLL.x, 0.0);
    CHECK_NEAR(fixture->frame.layers[0].scroll_cells.y, SCROLL.y, 0.0);
}

/* a figure cell is FINE_SCALE times smaller, so the same pixels are FINE_SCALE times the cells */
TEST_F(Layers, figure_layer_scrolls_by_the_same_distance_in_its_smaller_cells) {
    CHECK_NEAR(fixture->frame.layers[1].scroll_cells.x, SCROLL.x * FINE_SCALE, 0.0);
    CHECK_NEAR(fixture->frame.layers[1].scroll_cells.y, SCROLL.y * FINE_SCALE, 0.0);
}

TEST_F(Layers, sky_layer_comes_after_what_hides_it_and_never_scrolls) {
    const GlrLayer *sky = &fixture->frame.layers[2];
    CHECK(sky->grid == &fixture->out.sky);
    CHECK(sky->atlas == &fixture->world_atlas);
    CHECK_NEAR(sky->scroll_cells.x, 0, 0.0);
    CHECK_NEAR(sky->scroll_cells.y, 0, 0.0);
    CHECK(sky->sky && !fixture->frame.layers[0].sky && !fixture->frame.layers[1].sky);
}

TEST_F(Layers, no_view_layer_is_an_overlay) {
    CHECK(!fixture->frame.layers[0].overlay);
    CHECK(!fixture->frame.layers[1].overlay);
    CHECK(!fixture->frame.layers[2].overlay);
}

/* the panel with the pause menu is pushed last: without a place for it the game must not start */
TEST(one_layer_too_many_stops_the_game) {
    const pid_t child = fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        signal(SIGABRT, SIG_DFL);
        GlrFrame frame = { 0 };
        for (int32_t i = 0; i <= GLR_MAX_LAYERS; i++) {
            glr_frame_push(&frame, NULL, NULL, (Vec2){ 0, 0 }, false);
        }
        _exit(0);
    }
    int status = 0;
    REQUIRE(waitpid(child, &status, 0) == child);
    CHECK(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
}

static bool layers_setup(Layers *fixture) {
    if (!view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    fixture->out.scroll = SCROLL;
    ViewAtlases atlases = { &fixture->world_atlas, &fixture->fine_atlas };
    view_out_push_layers(&fixture->out, atlases, &fixture->frame);
    return true;
}

static void layers_teardown(Layers *fixture) {
    view_out_free(&fixture->out);
}
