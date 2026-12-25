#include <math.h>

#include "check.h"

#include "view.h"
#include "view_grounds.h"
#include "view_occlusion_fixture.h"

static const FigureBox GHOST_BOX = { { 20.4f, 19, 0 }, 0.3f,       2.0f,
                                     GHOST_BRIGHTNESS, CELL_GHOST, FIGURE_PERSON };

static ViewFrame frame_looking_at(ViewKind kind, const Sim *sim, Vec3 focus);
static ViewFrame side_frame(const Sim *sim, Vec3 focus);
static bool world_ghost_keeps(ViewKind kind, Vec3 look_at, Vec3 p);
static int32_t cells_with(const Grid *g, uint8_t flag);

TEST(slab_classes_on_level_ground) {
    ViewFrame f = side_frame(level_ground(), (Vec3){ 20, 20, 0 });
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 19, 0 }, 2.0f), SLAB_GHOST);
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 19, 0 }, 0.5f), SLAB_OPAQUE);
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 20, 0 }, 2.0f), SLAB_FAR); /* the focus itself */
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 45, 0 }, 2.0f), SLAB_FAR);
}

TEST(slab_ends_3_m_in_front_of_the_focus_and_30_m_behind_it) {
    ViewFrame f = side_frame(level_ground(), (Vec3){ 20, 20, 0 });
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 17.1f, 0 }, 0.3f), SLAB_OPAQUE);
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 16.9f, 0 }, 0.3f), SLAB_OUT);
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 49.9f, 0 }, 2.0f), SLAB_FAR);
    CHECK_INT(view_slab_class(&f, (Vec3){ 20, 50.1f, 0 }, 2.0f), SLAB_OUT);
}

/* what counts is how high it reaches over the ground she stands on, not its own height */
TEST(slab_class_follows_the_slope_in_front_of_the_focus) {
    static Sim slope;
    ground_cliff(&slope, CLIFF_FOOT_Y_M, -0.35f); /* rises towards the camera */
    const Terrain *t = &slope.terrain;
    Vec3 focus = { 40, CLIFF_FOOT_Y_M + 3, terrain_height(t, 40, CLIFF_FOOT_Y_M + 3) };
    Vec3 uphill = { 40, focus.y - 2, terrain_height(t, 40, focus.y - 2) }; /* 0.7 m higher */
    ViewFrame f = side_frame(&slope, focus);
    CHECK_INT(view_slab_class(&f, uphill, 0.5f), SLAB_GHOST);
    CHECK_INT(view_slab_class(&f, (Vec3){ 40, focus.y - 0.1f, focus.z }, 0.5f), SLAB_OPAQUE);
    ground_cliff(&slope, CLIFF_FOOT_Y_M, 0.35f); /* falls away towards it */
    focus.z = terrain_height(t, focus.x, focus.y);
    Vec3 downhill = { 40, focus.y - 2, terrain_height(t, 40, focus.y - 2) }; /* 0.7 m lower */
    f = side_frame(&slope, focus);
    CHECK_INT(view_slab_class(&f, downhill, 1.2f), SLAB_OPAQUE);
    CHECK_INT(view_slab_class(&f, downhill, 1.4f), SLAB_GHOST);
}

TEST(jumping_does_not_change_what_is_a_ghost) {
    ViewFrame standing = side_frame(level_ground(), (Vec3){ 20, 20, 0 });
    ViewFrame jumping = side_frame(level_ground(), (Vec3){ 20, 20, 0.8f });
    for (float height_m = 0.1f; height_m < 2; height_m += 0.1f) {
        CHECK_INT(view_slab_class(&jumping, (Vec3){ 20, 19, 0 }, height_m),
                  view_slab_class(&standing, (Vec3){ 20, 19, 0 }, height_m));
    }
}

TEST(slab_look_fades_and_ghosts) {
    ViewFrame f = side_frame(level_ground(), (Vec3){ 20, 20, 0 });
    SlabLook focus = view_slab_look(&f, (Vec3){ 20, 20, 0 }, 1.7f);
    SlabLook far = view_slab_look(&f, (Vec3){ 20, 40, 0 }, 1.7f);
    SlabLook ghost = view_slab_look(&f, (Vec3){ 20, 19, 0 }, 2.0f);
    SlabLook low = view_slab_look(&f, (Vec3){ 20, 19, 0 }, 0.3f);
    CHECK_NEAR(focus.brightness, 1.0, 0.0);
    CHECK_NEAR(far.brightness, 0.5, 1e-4);
    CHECK_NEAR(ghost.brightness, 0.35, 1e-4);
    CHECK_NEAR(low.brightness, 1.0, 0.0);
    CHECK_INT(ghost.flags, CELL_GHOST);
    CHECK_INT(focus.flags | far.flags | low.flags, 0);
}

/* scrolling the camera by one world cell must move a ghost's dots with it, not across it */
TEST(ghost_pattern_is_locked_to_the_world) {
    const float cpm = 8;
    Vec3 focus = { 20, 20, 0 };
    ViewOut here, scrolled;
    REQUIRE(view_out_init(&here, SCREEN_COLS, SCREEN_ROWS));
    if (!CHECK(view_out_init(&scrolled, SCREEN_COLS, SCREEN_ROWS))) {
        view_out_free(&here);
        return;
    }
    Camera camera = { focus, focus, cpm };
    ViewScene scene = scene_looking_at(level_ground(), &camera, focus);
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &here.world);
    draw_figure_box(&here.fine, &f, GHOST_BOX);
    camera.look_at.x = camera.prev_look_at.x = focus.x + 1 / cpm;
    f = view_frame_make(VIEW_SIDE, &scene, &scrolled.world);
    draw_figure_box(&scrolled.fine, &f, GHOST_BOX);
    int32_t moved_with_the_world = 0, drawn = ink_count(&here.fine);
    for (int32_t i = FINE_SCALE; i < here.fine.cols * here.fine.rows; i++) {
        moved_with_the_world += here.fine.cells[i].glyph != GLYPH_NONE &&
                                scrolled.fine.cells[i - FINE_SCALE].glyph != GLYPH_NONE;
    }
    CHECK(drawn > 0);
    CHECK_INT(moved_with_the_world, drawn);
    view_out_free(&here);
    view_out_free(&scrolled);
}

/* A tree is drawn on the world grid, whose origin moves by one cell at a time. Points of the
 * world, each in the middle of its cell, are projected as a tree would be while the camera
 * scrolls: keyed as view_ghost_keeps asks, each keeps or drops its dot the whole way. */
TEST(ghost_pattern_on_the_world_grid_is_locked_to_the_world) {
    int32_t switched = 0, kept = 0, points = 0;
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        for (int32_t point = 0; point < 40; point++) {
            Vec3 p = { 20 + (0.5f + (float)(point % 8)) / 8, 20, (0.5f + (float)(point / 8)) / 4 };
            p.z = (ViewKind)v == VIEW_SIDE ? p.z : 0;
            p.y = (ViewKind)v == VIEW_SIDE ? p.y : 20 + (0.5f + (float)(point / 8)) / 4;
            bool kept_at_first = world_ghost_keeps((ViewKind)v, (Vec3){ 20, 20, 0 }, p);
            for (int32_t scroll = 1; scroll <= 16; scroll++) {
                float moved_m = (float)scroll / 32; /* a quarter of a column at a time */
                Vec3 look_at = { 20 + moved_m, 20 + moved_m, moved_m };
                switched += world_ghost_keeps((ViewKind)v, look_at, p) != kept_at_first;
            }
            kept += kept_at_first;
            points++;
        }
    }
    CHECK_INT(switched, 0);
    CHECK_INT(kept * 2, points);
}

/* four drops of rain cover a cell of the ground: its glyph goes, the earth stays */
TEST(ground_cell_cleared_behind_thin_things_stays_solid) {
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    grid_put_flagged(&out.world, (CellPos){ 0, 0 }, 9, (FlaggedCell){ INK, CELL_SOLID });
    for (int32_t i = 0; i < FINE_SCALE * FINE_SCALE; i++) {
        grid_put_depth(&out.fine, (CellPos){ i % FINE_SCALE, i / FINE_SCALE }, 2, INK);
    }
    view_resolve_occlusion(&out);
    CHECK_INT(out.world.cells[0].glyph, GLYPH_NONE);
    CHECK_INT(out.world.flags[0], CELL_SOLID);
    view_out_free(&out);
}

TEST(ghost_is_dots_and_keeps_every_other_cell) {
    Vec3 focus = { 20, 20, 0 };
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    ViewFrame f = side_frame(level_ground(), focus);
    draw_figure_box(&out.fine, &f, GHOST_BOX);
    int32_t touching = 0, drawn = ink_count(&out.fine);
    for (int32_t i = 0; i < out.fine.cols * (out.fine.rows - 1); i++) {
        touching += out.fine.cells[i].glyph != GLYPH_NONE &&
                    (out.fine.cells[i + 1].glyph != GLYPH_NONE ||
                     out.fine.cells[i + out.fine.cols].glyph != GLYPH_NONE);
    }
    CHECK_INT(touching, 0);
    CHECK_INT(cells_with(&out.fine, CELL_SOLID), 0); /* see-through */
    FigureBox solid = GHOST_BOX;
    solid.flags = 0;
    grid_clear(&out.fine);
    draw_figure_box(&out.fine, &f, solid);
    CHECK_NEAR(drawn, ink_count(&out.fine) / 2.0, 0.5);
    CHECK_INT(cells_with(&out.fine, CELL_SOLID), ink_count(&out.fine));
    view_out_free(&out);
}

/* a frame of the test screen at 8 cells per metre, camera and focus on the same point */
static ViewFrame frame_looking_at(ViewKind kind, const Sim *sim, Vec3 focus) {
    Camera camera = { focus, focus, 8 };
    ViewScene scene = scene_looking_at(sim, &camera, focus);
    Grid grid = { .cols = SCREEN_COLS + 1, .rows = SCREEN_ROWS + 1 };
    return view_frame_make(kind, &scene, &grid);
}

static ViewFrame side_frame(const Sim *sim, Vec3 focus) {
    return frame_looking_at(VIEW_SIDE, sim, focus);
}

/* what a layer on the world grid does for a ghost's point p */
static bool world_ghost_keeps(ViewKind kind, Vec3 look_at, Vec3 p) {
    ViewFrame f = frame_looking_at(kind, level_ground(), look_at);
    ScreenPos at = view_project(&f, p);
    CellPos world_cell = { f.origin_col + floor_to_i32(at.col),
                           f.origin_row + floor_to_i32(at.row) };
    return view_ghost_keeps(world_cell);
}

static int32_t cells_with(const Grid *g, uint8_t flag) {
    int32_t count = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        count += (g->flags[i] & flag) != 0;
    }
    return count;
}
