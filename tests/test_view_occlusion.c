/* who hides whom: the resolve between the two grids, figures against figures, the ground
 * against figures in both views, and the side view's slab rule */
#include "check.h"

#include <math.h>
#include <stddef.h>

#include "view.h"
#include "view_worlds.h"

#define SCREEN_COLS 120
#define SCREEN_ROWS 60
#define WALK_COLS 40 /* room for one figure at the closest zoom: these tests draw thousands */
#define WALK_ROWS 48
#define ZOOM_STEPS 3
#define FIGURE_RADIUS_M 0.3f
#define FIGURE_HEIGHT_M 1.7f
#define LOW_HEIGHT_M 0.5f    /* under FOREGROUND_MAX_HEIGHT_M: never a ghost */
#define HIDDEN_HEIGHT_M 0.4f /* past the crest its head stays below the crest line */
#define HEIGHT_TOLERANCE_M 1e-3f
#define CLIFF_FOOT_Y_M 60.0f
#define HILL_X_M 64.0f
#define HILL_Y_M 64.0f
#define WALK_STEP_M 0.03f /* a slow walk: every sub-cell phase of the feet gets its turn */

typedef struct { /* how draw_one_figure looks at its figure */
    ViewKind kind;
    float cpm;
    float height_m;
} Shot;

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };
static const Cell INK = { 'x' - GLYPH_FIRST, 9, 9, 9 };

static ViewScene scene_looking_at(const World *w, const Camera *camera, Vec3 focus);
static int32_t ink_count(const Grid *g);
static int32_t draw_one_figure(World *w, Shot shot, Vec3 feet, ViewOut *out);
static int32_t bare_figure_cells(Shot shot, ViewOut *out);
static void check_walking_north_is_never_cut(World *w, float from_y_m, float to_y_m);

TEST(resolve_hides_figure_cells_behind_the_world_cell) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 8, 4));
    const float ground_m = 5.0f;
    CellPos behind = { 4, 2 }, in_front = { 5, 2 }, tied = { 4, 3 }, just_behind = { 5, 3 };
    grid_put_depth(&out.world, (CellPos){ 2, 1 }, ground_m, INK);
    grid_put_depth(&out.fine, behind, ground_m + 1, INK);
    grid_put_depth(&out.fine, in_front, ground_m - 1, INK);
    grid_put_depth(&out.fine, tied, ground_m + DEPTH_EPSILON_M * 0.9f, INK);
    grid_put_depth(&out.fine, just_behind, ground_m + DEPTH_EPSILON_M * 1.1f, INK);
    view_resolve_occlusion(&out);
    const Grid *fine = &out.fine;
    int32_t cleared = behind.col + behind.row * fine->cols;
    /* a figure cell behind the world cell is emptied, depth included */
    CHECK(fine->cells[cleared].glyph == GLYPH_NONE && fine->depth_m[cleared] == DEPTH_FAR_M);
    /* a figure cell in front survives */
    CHECK_INT(fine->cells[in_front.col + in_front.row * fine->cols].glyph, INK.glyph);
    /* within the epsilon the figure wins the tie */
    CHECK_INT(fine->cells[tied.col + tied.row * fine->cols].glyph, INK.glyph);
    /* just beyond the epsilon it is hidden */
    CHECK_INT(fine->cells[just_behind.col + just_behind.row * fine->cols].glyph, GLYPH_NONE);
    /* the world cell stays: the figure cells left do not cover it */
    CHECK_INT(out.world.cells[2 + 1 * out.world.cols].glyph, INK.glyph);
    view_out_free(&out);
}

TEST(resolve_blanks_a_world_cell_under_a_block_of_figure_cells) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 8, 4));
    CellPos covered = { 1, 1 }, part_covered = { 3, 1 };
    grid_put_flagged(&out.world, covered, 5.0f, (FlaggedCell){ INK, CELL_WET });
    grid_put_depth(&out.world, part_covered, 5.0f, INK);
    for (int32_t k = 0; k < FINE_SCALE * FINE_SCALE; k++) {
        CellPos offset = { k % FINE_SCALE, k / FINE_SCALE };
        grid_put_depth(&out.fine,
                       (CellPos){ covered.col * FINE_SCALE + offset.col,
                                  covered.row * FINE_SCALE + offset.row },
                       4.0f, INK);
        if (k > 0) {
            grid_put_depth(&out.fine,
                           (CellPos){ part_covered.col * FINE_SCALE + offset.col,
                                      part_covered.row * FINE_SCALE + offset.row },
                           4.0f, INK);
        }
    }
    view_resolve_occlusion(&out);
    int32_t blank = covered.col + covered.row * out.world.cols;
    /* a world cell under a full block of nearer figure cells is emptied */
    CHECK(out.world.cells[blank].glyph == GLYPH_NONE && out.world.depth_m[blank] == DEPTH_FAR_M &&
          out.world.flags[blank] == 0);
    /* one figure cell missing and the world cell still shows */
    CHECK_INT(out.world.cells[part_covered.col + part_covered.row * out.world.cols].glyph,
              INK.glyph);
    /* no figure cell was touched */
    CHECK(ink_count(&out.fine) == 2 * FINE_SCALE * FINE_SCALE - 1);
    view_out_free(&out);
}

TEST(resolve_leaves_cells_with_nothing_over_or_under_them) {
    ViewOut out;
    REQUIRE(view_out_init(&out, 8, 4));
    grid_put_depth(&out.world, (CellPos){ 0, 0 }, 5.0f, INK);
    for (int32_t col = 4; col < 4 + FINE_SCALE; col++) {
        for (int32_t row = 4; row < 4 + FINE_SCALE; row++) {
            grid_put_depth(&out.fine, (CellPos){ col, row }, 900.0f, INK);
        }
    }
    view_resolve_occlusion(&out);
    /* a world cell with nothing over it stays */
    CHECK_INT(ink_count(&out.world), 1);
    /* figure cells over an empty world cell stay, however far they are */
    CHECK(ink_count(&out.fine) == FINE_SCALE * FINE_SCALE);
    view_out_free(&out);
}

TEST(slab_classes) {
    Camera camera = { { 20, 20, 0 }, { 20, 20, 0 }, 8 };
    ViewScene scene = scene_looking_at(NULL, &camera, (Vec3){ 20, 20, 0 });
    Grid grid = { .cols = SCREEN_COLS + 1, .rows = SCREEN_ROWS + 1 };
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &grid);
    /* 2 m tall, 1 m nearer than the focus */
    CHECK_INT(view_slab_class(&f, 19, 2.0f), SLAB_GHOST);
    /* 0.3 m tall, 1 m nearer than the focus */
    CHECK_INT(view_slab_class(&f, 19, 0.3f), SLAB_OPAQUE);
    /* the focus itself is never a ghost */
    CHECK_INT(view_slab_class(&f, 20, 2.0f), SLAB_FAR);
    /* behind the focus, inside the slab */
    CHECK_INT(view_slab_class(&f, 45, 2.0f), SLAB_FAR);
    /* nearer than the slab */
    CHECK_INT(view_slab_class(&f, 20 - SLAB_NEAR_M - 0.1f, 0.3f), SLAB_OUT);
    /* beyond the slab */
    CHECK_INT(view_slab_class(&f, 20 + SLAB_FAR_M + 0.1f, 2.0f), SLAB_OUT);
}

TEST(slab_look_fades_and_ghosts) {
    const float tolerance = 1e-4f;
    Camera camera = { { 20, 20, 0 }, { 20, 20, 0 }, 8 };
    ViewScene scene = scene_looking_at(NULL, &camera, (Vec3){ 20, 20, 0 });
    Grid grid = { .cols = SCREEN_COLS + 1, .rows = SCREEN_ROWS + 1 };
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &grid);
    SlabLook focus = view_slab_look(&f, 20, 1.7f), far = view_slab_look(&f, 20 + SLAB_FADE_M, 1.7f);
    SlabLook ghost = view_slab_look(&f, 19, 2.0f), low = view_slab_look(&f, 19, 0.3f);
    /* the focus is drawn at full brightness */
    CHECK(focus.brightness == 1 && focus.flags == 0);
    /* SLAB_FADE_M behind is half brightness */
    CHECK(fabsf(far.brightness - 0.5f) < tolerance);
    /* a ghost is dim and flagged */
    CHECK(fabsf(ghost.brightness - GHOST_BRIGHTNESS) < tolerance && ghost.flags == CELL_GHOST);
    /* a low thing in front is drawn as it is */
    CHECK(low.brightness == 1 && low.flags == 0);
}

/* looking down, a standing figure's head is nearer the camera than its feet and no cell is
 * farther than the feet; from the side every cell is at the figure's y */
TEST(figure_depth_runs_from_its_feet_towards_its_head) {
    const float tolerance_m = 1e-3f;
    Vec3 feet_at = { 20.03f, 20.01f, 0.3f }, head_at = { 20.03f, 20.01f, 0.3f + FIGURE_HEIGHT_M };
    Camera camera = { feet_at, feet_at, 8 };
    ViewScene scene = scene_looking_at(NULL, &camera, feet_at);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        ViewFrame f = view_frame_make((ViewKind)v, &scene, &out.world);
        ScreenPos feet = view_project(&f, feet_at), head = view_project(&f, head_at);
        grid_clear(&out.fine);
        draw_figure_box(&out.fine, &f,
                        (FigureBox){ feet_at, FIGURE_RADIUS_M, FIGURE_HEIGHT_M, 1, 0 });
        float nearest_m = DEPTH_FAR_M, farthest_m = -DEPTH_FAR_M;
        for (int32_t i = 0; i < out.fine.cols * out.fine.rows; i++) {
            if (out.fine.cells[i].glyph != GLYPH_NONE) {
                nearest_m = fminf(nearest_m, out.fine.depth_m[i]);
                farthest_m = fmaxf(farthest_m, out.fine.depth_m[i]);
            }
        }
        float row_step_m = (feet.depth_m - head.depth_m) / ((feet.row - head.row) * FINE_SCALE);
        /* the bottom row is at the feet's depth */
        CHECK(fabsf(farthest_m - feet.depth_m) < tolerance_m);
        /* the top row is within a row of the head's depth */
        CHECK(nearest_m >= head.depth_m - tolerance_m && nearest_m <= head.depth_m + row_step_m);
    }
    view_out_free(&out);
}

TEST(figures_hide_each_other_in_any_draw_order) {
    Camera camera = { { 20, 20, 0 }, { 20, 20, 0 }, 16 };
    ViewScene scene = scene_looking_at(NULL, &camera, (Vec3){ 20, 20, 0 });
    FigureBox near_box = { { 20, 19.5f, 0 }, 0.3f, 1.0f, 1, 0 };
    FigureBox far_box = { { 20.2f, 20.2f, 0 }, 0.3f, 1.7f, 0.5f, 0 };
    ViewOut a, b;
    REQUIRE(view_out_init(&a, SCREEN_COLS, SCREEN_ROWS));
    if (!CHECK(view_out_init(&b, SCREEN_COLS, SCREEN_ROWS))) {
        view_out_free(&a);
        return;
    }
    for (int32_t v = 0; v < VIEW_KIND_COUNT; v++) {
        ViewFrame f = view_frame_make((ViewKind)v, &scene, &a.world);
        grid_clear(&a.fine);
        grid_clear(&b.fine);
        draw_figure_box(&a.fine, &f, near_box);
        draw_figure_box(&a.fine, &f, far_box);
        draw_figure_box(&b.fine, &f, far_box);
        draw_figure_box(&b.fine, &f, near_box);
        int32_t single = ink_count(&b.fine);
        grid_clear(&b.fine);
        draw_figure_box(&b.fine, &f, far_box);
        /* the two boxes overlap without one hiding the other whole */
        CHECK(single > ink_count(&b.fine));
        draw_figure_box(&b.fine, &f, near_box);
        /* near first or far first: the same picture */
        CHECK(grid_hash(&a.fine) == grid_hash(&b.fine));
    }
    view_out_free(&a);
    view_out_free(&b);
}

/* scrolling the camera by one world cell must move a ghost's dots with it, not across it */
TEST(ghost_pattern_is_locked_to_the_world) {
    const float cpm = 8;
    Vec3 focus = { 20, 20, 0 };
    FigureBox ghost = { { 20.4f, 19, 0 }, 0.3f, 2.0f, GHOST_BRIGHTNESS, CELL_GHOST };
    ViewOut here, scrolled;
    REQUIRE(view_out_init(&here, SCREEN_COLS, SCREEN_ROWS));
    if (!CHECK(view_out_init(&scrolled, SCREEN_COLS, SCREEN_ROWS))) {
        view_out_free(&here);
        return;
    }
    Camera camera = { focus, focus, cpm };
    ViewScene scene = scene_looking_at(NULL, &camera, focus);
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &here.world);
    draw_figure_box(&here.fine, &f, ghost);
    camera.look_at.x = camera.prev_look_at.x = focus.x + 1 / cpm;
    f = view_frame_make(VIEW_SIDE, &scene, &scrolled.world);
    draw_figure_box(&scrolled.fine, &f, ghost);
    int32_t moved_with_the_world = 0, touching = 0, drawn = ink_count(&here.fine);
    for (int32_t i = FINE_SCALE; i < here.fine.cols * (here.fine.rows - 1); i++) {
        bool kept = here.fine.cells[i].glyph != GLYPH_NONE;
        moved_with_the_world += kept && scrolled.fine.cells[i - FINE_SCALE].glyph != GLYPH_NONE;
        touching += kept && (here.fine.cells[i + 1].glyph != GLYPH_NONE ||
                             here.fine.cells[i + here.fine.cols].glyph != GLYPH_NONE);
    }
    /* every ghost cell is the same world cell after the scroll */
    CHECK(drawn > 0 && moved_with_the_world == drawn);
    /* ghost cells are dots: none has a neighbour beside or below it */
    CHECK_INT(touching, 0);
    int32_t box_cells = 0;
    ghost.flags = 0;
    grid_clear(&scrolled.fine);
    draw_figure_box(&scrolled.fine, &f, ghost);
    box_cells = ink_count(&scrolled.fine);
    /* a ghost keeps every other cell */
    CHECK(drawn * 2 >= box_cells - 1 && drawn * 2 <= box_cells + 1);
    view_out_free(&here);
    view_out_free(&scrolled);
}

/* a low figure in the wall's shadow is gone; close in front of the wall, where her head is
 * drawn over its face, and on top of it, she is whole */
TEST(topdown_wall_hides_a_figure_behind_it_only) {
    static World wall, level;
    world_init_level(&level, 0);
    world_init_wall(&wall);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Shot low = { VIEW_TOPDOWN, ZOOM_CPM[zoom], LOW_HEIGHT_M };
        Shot tall = { VIEW_TOPDOWN, ZOOM_CPM[zoom], FIGURE_HEIGHT_M };
        Vec3 behind = { 40, WALL_NORTH_POST + 1.3f, 0 };
        Vec3 in_front = { 40, WALL_SOUTH_POST - 1.1f, 0 };
        Vec3 on_top = { 40, WALL_SOUTH_POST + 1.0f, WALL_HEIGHT_M };
        int32_t whole = bare_figure_cells(tall, &out);
        /* a figure on level ground is whole */
        CHECK(draw_one_figure(&level, tall, (Vec3){ 40, 40, 0 }, &out) == whole);
        /* a low figure right behind the wall is hidden */
        CHECK_INT(draw_one_figure(&wall, low, behind, &out), 0);
        /* a figure close in front of the wall is whole */
        CHECK_INT(draw_one_figure(&wall, tall, in_front, &out), whole);
        /* a figure standing on the wall is whole */
        CHECK_INT(draw_one_figure(&wall, tall, on_top, &out), whole);
    }
    view_out_free(&out);
}

/* walking slowly over the hill along its north-south line, on the slope facing the camera and
 * on the one facing away, the ground she stands on never cuts into her: not in either view, not
 * at any zoom, so nothing flickers at her feet */
TEST(figure_walking_over_the_hill_is_never_cut) {
    static World hill;
    world_init(&hill, 1);
    check_walking_north_is_never_cut(&hill, HILL_Y_M - 8, HILL_Y_M + 8);
}

/* from the level ground in front of it, over its foot, up the face and onto the top */
TEST(figure_climbing_a_steep_face_is_never_cut) {
    static World cliff;
    static const float SLOPES[] = { 1.2f, 2.0f, 5.0f }; /* 50, 63 and 79 degrees */
    for (int32_t i = 0; i < (int32_t)(sizeof SLOPES / sizeof SLOPES[0]); i++) {
        world_init_cliff(&cliff, CLIFF_FOOT_Y_M, SLOPES[i]);
        check_walking_north_is_never_cut(&cliff, CLIFF_FOOT_Y_M - 1,
                                         CLIFF_FOOT_Y_M + CLIFF_RUN_M + 1);
    }
}

TEST(side_block_hides_shins_and_a_tall_post_is_a_ghost) {
    static World w;
    world_init_level(&w, 0);
    Vec3 focus = { 40, 40, 0 };
    const float block_y_m = focus.y - 1.5f, post_y_m = focus.y - 1.0f;
    world_add_entity(&w, focus, FIGURE_RADIUS_M, FIGURE_HEIGHT_M);
    world_add_entity(&w, (Vec3){ focus.x, block_y_m, 0 }, 0.5f, 0.5f);
    world_add_entity(&w, (Vec3){ focus.x, post_y_m, 0 }, 0.1f, 2.0f);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Camera camera = { focus, focus, 16 };
    ViewScene scene = scene_looking_at(&w, &camera, focus);
    view_draw(VIEW_SIDE, &scene, &out);
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &out.world);
    ScreenPos shin = view_project(&f, (Vec3){ focus.x + 0.25f, focus.y, 0.25f });
    CellPos shin_cell = { floor_to_int(shin.col * FINE_SCALE),
                          floor_to_int(shin.row * FINE_SCALE) };
    /* the low block in front covers her shins */
    CHECK_NEAR(out.fine.depth_m[shin_cell.col + shin_cell.row * out.fine.cols], block_y_m, 0.0);
    int32_t hers = 0, ghost_cells = 0, other = 0;
    ScreenPos chest = view_project(&f, (Vec3){ focus.x, focus.y, 1.2f });
    int32_t row = floor_to_int(chest.row * FINE_SCALE), mid = floor_to_int(chest.col * FINE_SCALE);
    for (int32_t col = mid - 1; col <= mid + 1; col++) {
        int32_t i = col + row * out.fine.cols;
        bool is_ghost = out.fine.depth_m[i] == post_y_m && (out.fine.flags[i] & CELL_GHOST) != 0;
        bool is_hers = out.fine.depth_m[i] == focus.y && out.fine.flags[i] == 0;
        ghost_cells += is_ghost;
        hers += is_hers;
        other += !is_ghost && !is_hers;
    }
    /* across the tall post in front, ghost cells and her own cells alternate */
    CHECK(ghost_cells > 0 && hers > 0 && other == 0);
    view_out_free(&out);
}

/* the focus stands on the 3 m wall; someone 5 m behind it on the low ground is below the cut */
TEST(side_ground_at_the_cut_hides_what_is_behind_and_below) {
    static World w;
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        world_init_wall(&w);
        Vec3 focus = { 40, WALL_SOUTH_POST + 1.0f, WALL_HEIGHT_M }, behind = { 40, focus.y + 5, 0 };
        world_add_entity(&w, behind, FIGURE_RADIUS_M, FIGURE_HEIGHT_M);
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&w, &camera, focus);
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: lower ground behind the cut does not show through */
        CHECK_INT(ink_count(&out.fine), 0);
        w.ents[0].pos.z = w.ents[0].prev.z = WALL_HEIGHT_M + 2;
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: the same figure lifted above the cut is drawn */
        CHECK(ink_count(&out.fine) > 0);
    }
    view_out_free(&out);
}

/* a low thing in front of the focus stands in front of the cross-section too */
TEST(side_ground_at_the_cut_leaves_what_is_in_front) {
    static World w;
    world_init_level(&w, 0);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Shot shot = { VIEW_SIDE, 16, LOW_HEIGHT_M };
    Vec3 focus = { 40, 40, 0 }, in_front = { 40, focus.y - 1, 0 };
    int32_t whole = bare_figure_cells(shot, &out);
    /* side: the focus's own feet are whole */
    CHECK_INT(draw_one_figure(&w, shot, focus, &out), whole);
    w.nents = 0;
    world_add_entity(&w, in_front, FIGURE_RADIUS_M, LOW_HEIGHT_M);
    Camera camera = { focus, focus, shot.cpm };
    ViewScene scene = scene_looking_at(&w, &camera, focus);
    view_draw(VIEW_SIDE, &scene, &out);
    /* side: the cut hides nothing in front of it */
    CHECK(whole > 0 && ink_count(&out.fine) == whole);
    view_out_free(&out);
}

/* she stands on the low ground south of the hill; someone low just past its crest is gone,
 * someone on the slope facing her is there */
TEST(side_hill_further_back_hides_who_is_behind_it) {
    static World hill;
    world_init(&hill, 1);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Vec3 focus = { HILL_X_M, HILL_Y_M - 20, 0 };
    const float past_the_crest_y_m = HILL_Y_M + 6, near_slope_y_m = HILL_Y_M - 6;
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&hill, &camera, focus);
        Vec3 feet = { HILL_X_M, past_the_crest_y_m, 0 };
        feet.z = terrain_height(&hill.terrain, feet.x, feet.y);
        hill.nents = 0;
        world_add_entity(&hill, feet, FIGURE_RADIUS_M, HIDDEN_HEIGHT_M);
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: a low figure past the crest is hidden */
        CHECK_INT(ink_count(&out.fine), 0);
        hill.ents[0].pos.y = hill.ents[0].prev.y = near_slope_y_m; /* the same height there */
        view_draw(VIEW_SIDE, &scene, &out);
        /* side: on the slope facing her it is drawn */
        CHECK(ink_count(&out.fine) > 0);
    }
    view_out_free(&out);
}

TEST(side_land_behind_shows_only_what_rises_above_the_cut) {
    static World hill, level;
    world_init(&hill, 1);
    world_init_level(&level, 0);
    ViewOut out;
    REQUIRE(view_out_init(&out, SCREEN_COLS, SCREEN_ROWS));
    Vec3 focus = { HILL_X_M, HILL_Y_M - 20, 0 };
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&level, &camera, focus);
        view_draw(VIEW_SIDE, &scene, &out);
        int32_t behind = 0, off_the_land = 0;
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            behind += out.world.cells[i].glyph != GLYPH_NONE && out.world.depth_m[i] > focus.y;
        }
        /* side: level land behind the cut adds no cell */
        CHECK_INT(behind, 0);
        scene.world = &hill;
        view_draw(VIEW_SIDE, &scene, &out);
        ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &out.world);
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            if (out.world.cells[i].glyph == GLYPH_NONE || out.world.depth_m[i] <= focus.y) {
                continue;
            }
            ScreenPos bottom = { (float)(i % out.world.cols) + 0.5f,
                                 (float)(i / out.world.cols) + 1, out.world.depth_m[i] };
            Vec3 p = view_unproject(&f, bottom);
            float here_m = terrain_height(&hill.terrain, p.x, p.y);
            float nearer_m = terrain_height(&hill.terrain, p.x, p.y - 1);
            behind++;
            off_the_land += p.z > here_m + HEIGHT_TOLERANCE_M ||
                            p.z < nearer_m - 1 / f.rpm - HEIGHT_TOLERANCE_M;
        }
        /* side: the hill further back rises above the cut */
        CHECK(behind > 0);
        /* side: its cells carry the depth of the land they show */
        CHECK_INT(off_the_land, 0);
    }
    view_out_free(&out);
}

static ViewScene scene_looking_at(const World *w, const Camera *camera, Vec3 focus) {
    return (ViewScene){ w, camera, 1.0f, focus };
}

static int32_t ink_count(const Grid *g) {
    int32_t ink = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        ink += g->cells[i].glyph != GLYPH_NONE;
    }
    return ink;
}

/* the world's only entity, looked straight at; returns how many of its cells are left */
static int32_t draw_one_figure(World *w, Shot shot, Vec3 feet, ViewOut *out) {
    w->nents = 0;
    world_add_entity(w, feet, FIGURE_RADIUS_M, shot.height_m);
    Camera camera = { feet, feet, shot.cpm };
    ViewScene scene = scene_looking_at(w, &camera, feet);
    view_draw(shot.kind, &scene, out);
    return ink_count(&out->fine);
}

/* the same figure with no ground and no resolve: every cell of its box */
static int32_t bare_figure_cells(Shot shot, ViewOut *out) {
    Vec3 feet = { 40, 40, 0 };
    Camera camera = { feet, feet, shot.cpm };
    ViewScene scene = scene_looking_at(NULL, &camera, feet);
    ViewFrame f = view_frame_make(shot.kind, &scene, &out->world);
    grid_clear(&out->fine);
    draw_figure_box(&out->fine, &f, (FigureBox){ feet, FIGURE_RADIUS_M, shot.height_m, 1, 0 });
    return ink_count(&out->fine);
}

/* in both views, at every zoom */
static void check_walking_north_is_never_cut(World *w, float from_y_m, float to_y_m) {
    ViewOut out;
    REQUIRE(view_out_init(&out, WALK_COLS, WALK_ROWS));
    for (int32_t shot_index = 0; shot_index < VIEW_KIND_COUNT * ZOOM_STEPS; shot_index++) {
        Shot shot = { (ViewKind)(shot_index / ZOOM_STEPS), ZOOM_CPM[shot_index % ZOOM_STEPS],
                      FIGURE_HEIGHT_M };
        int32_t whole = bare_figure_cells(shot, &out), cut_into = 0;
        for (float y = from_y_m; y < to_y_m; y += WALK_STEP_M) {
            Vec3 feet = { HILL_X_M, y, terrain_height(&w->terrain, HILL_X_M, y) };
            cut_into += draw_one_figure(w, shot, feet, &out) != whole;
        }
        CHECK_INT(cut_into, 0);
    }
    view_out_free(&out);
}
