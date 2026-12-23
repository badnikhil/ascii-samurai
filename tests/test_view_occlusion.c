/* who hides whom: the resolve between the two grids, figures against figures, the ground
 * against figures in both views, and the side view's slab rule */
#include "selftest.h"

#include <math.h>
#include <string.h>

#include "check.h"
#include "view.h"

#define SCREEN_COLS 120
#define SCREEN_ROWS 60
#define ZOOM_STEPS 3
#define FIGURE_RADIUS_M 0.3f
#define FIGURE_HEIGHT_M 1.7f
#define LOW_HEIGHT_M 0.5f    /* under FOREGROUND_MAX_HEIGHT_M: never a ghost */
#define HIDDEN_HEIGHT_M 0.4f /* past the crest its head stays below the crest line */
#define HEIGHT_TOLERANCE_M 1e-3f
#define HILL_X_M 64.0f
#define HILL_Y_M 64.0f
#define WALL_HEIGHT_M 3.0f
#define WALL_SOUTH_POST 60 /* the wall stands on terrain rows 60..62 */
#define WALL_NORTH_POST 62
#define WALK_STEP_M 0.03f /* a slow walk: every sub-cell phase of the feet gets its turn */

typedef struct { /* how draw_one_figure looks at its figure */
    ViewKind kind;
    float cpm;
    float height_m;
} Shot;

static const float ZOOM_CPM[ZOOM_STEPS] = { 8, 16, 32 };
static const Cell INK = { 'x' - GLYPH_FIRST, 9, 9, 9 };

static int32_t test_resolve_hides_figure_cells_behind_the_world_cell(void);
static int32_t test_resolve_blanks_a_world_cell_under_a_block_of_figure_cells(void);
static int32_t test_resolve_leaves_cells_with_nothing_over_or_under_them(void);
static int32_t test_slab_classes(void);
static int32_t test_slab_look_fades_and_ghosts(void);
static int32_t test_figure_depth_runs_from_its_feet_towards_its_head(void);
static int32_t test_figures_hide_each_other_in_any_draw_order(void);
static int32_t test_ghost_pattern_is_locked_to_the_world(void);
static int32_t test_topdown_wall_hides_a_figure_behind_it_only(void);
static int32_t test_figure_walking_over_the_hill_is_never_cut(void);
static int32_t test_side_block_hides_shins_and_a_tall_post_is_a_ghost(void);
static int32_t test_side_ground_at_the_cut_hides_what_is_behind_and_below(void);
static int32_t test_side_ground_at_the_cut_leaves_what_is_in_front(void);
static int32_t test_side_hill_further_back_hides_who_is_behind_it(void);
static int32_t test_side_land_behind_shows_only_what_rises_above_the_cut(void);
static ViewScene scene_looking_at(const World *w, const Camera *camera, Vec3 focus);
static int32_t ink_count(const Grid *g);
static int32_t draw_one_figure(World *w, Shot shot, Vec3 feet, ViewOut *out);
static int32_t bare_figure_cells(Shot shot, ViewOut *out);
static void world_init_level(World *w);
static void world_init_wall(World *w);

int32_t test_view_occlusion_run(void) {
    return test_resolve_hides_figure_cells_behind_the_world_cell() +
           test_resolve_blanks_a_world_cell_under_a_block_of_figure_cells() +
           test_resolve_leaves_cells_with_nothing_over_or_under_them() + test_slab_classes() +
           test_slab_look_fades_and_ghosts() +
           test_figure_depth_runs_from_its_feet_towards_its_head() +
           test_figures_hide_each_other_in_any_draw_order() +
           test_ghost_pattern_is_locked_to_the_world() +
           test_topdown_wall_hides_a_figure_behind_it_only() +
           test_figure_walking_over_the_hill_is_never_cut() +
           test_side_block_hides_shins_and_a_tall_post_is_a_ghost() +
           test_side_ground_at_the_cut_hides_what_is_behind_and_below() +
           test_side_ground_at_the_cut_leaves_what_is_in_front() +
           test_side_hill_further_back_hides_who_is_behind_it() +
           test_side_land_behind_shows_only_what_rises_above_the_cut();
}

static int32_t test_resolve_hides_figure_cells_behind_the_world_cell(void) {
    int32_t failures = 0;
    ViewOut out;
    if (!view_out_init(&out, 8, 4)) {
        CHECK(false, "view_out_init");
        return failures;
    }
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
    CHECK(fine->cells[cleared].glyph == GLYPH_NONE && fine->depth_m[cleared] == DEPTH_FAR_M,
          "a figure cell behind the world cell is emptied, depth included");
    CHECK(fine->cells[in_front.col + in_front.row * fine->cols].glyph == INK.glyph,
          "a figure cell in front survives");
    CHECK(fine->cells[tied.col + tied.row * fine->cols].glyph == INK.glyph,
          "within the epsilon the figure wins the tie");
    CHECK(fine->cells[just_behind.col + just_behind.row * fine->cols].glyph == GLYPH_NONE,
          "just beyond the epsilon it is hidden");
    CHECK(out.world.cells[2 + 1 * out.world.cols].glyph == INK.glyph,
          "the world cell stays: the figure cells left do not cover it");
    view_out_free(&out);
    return failures;
}

static int32_t test_resolve_blanks_a_world_cell_under_a_block_of_figure_cells(void) {
    int32_t failures = 0;
    ViewOut out;
    if (!view_out_init(&out, 8, 4)) {
        CHECK(false, "view_out_init");
        return failures;
    }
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
    CHECK(out.world.cells[blank].glyph == GLYPH_NONE && out.world.depth_m[blank] == DEPTH_FAR_M &&
              out.world.flags[blank] == 0,
          "a world cell under a full block of nearer figure cells is emptied");
    CHECK(out.world.cells[part_covered.col + part_covered.row * out.world.cols].glyph == INK.glyph,
          "one figure cell missing and the world cell still shows");
    CHECK(ink_count(&out.fine) == 2 * FINE_SCALE * FINE_SCALE - 1, "no figure cell was touched");
    view_out_free(&out);
    return failures;
}

static int32_t test_resolve_leaves_cells_with_nothing_over_or_under_them(void) {
    int32_t failures = 0;
    ViewOut out;
    if (!view_out_init(&out, 8, 4)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    grid_put_depth(&out.world, (CellPos){ 0, 0 }, 5.0f, INK);
    for (int32_t col = 4; col < 4 + FINE_SCALE; col++) {
        for (int32_t row = 4; row < 4 + FINE_SCALE; row++) {
            grid_put_depth(&out.fine, (CellPos){ col, row }, 900.0f, INK);
        }
    }
    view_resolve_occlusion(&out);
    CHECK(ink_count(&out.world) == 1, "a world cell with nothing over it stays");
    CHECK(ink_count(&out.fine) == FINE_SCALE * FINE_SCALE,
          "figure cells over an empty world cell stay, however far they are");
    view_out_free(&out);
    return failures;
}

static int32_t test_slab_classes(void) {
    int32_t failures = 0;
    Camera camera = { { 20, 20, 0 }, { 20, 20, 0 }, 8 };
    ViewScene scene = scene_looking_at(NULL, &camera, (Vec3){ 20, 20, 0 });
    Grid grid = { .cols = SCREEN_COLS + 1, .rows = SCREEN_ROWS + 1 };
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &grid);
    CHECK(view_slab_class(&f, 19, 2.0f) == SLAB_GHOST, "2 m tall, 1 m nearer than the focus");
    CHECK(view_slab_class(&f, 19, 0.3f) == SLAB_OPAQUE, "0.3 m tall, 1 m nearer than the focus");
    CHECK(view_slab_class(&f, 20, 2.0f) == SLAB_FAR, "the focus itself is never a ghost");
    CHECK(view_slab_class(&f, 45, 2.0f) == SLAB_FAR, "behind the focus, inside the slab");
    CHECK(view_slab_class(&f, 20 - SLAB_NEAR_M - 0.1f, 0.3f) == SLAB_OUT, "nearer than the slab");
    CHECK(view_slab_class(&f, 20 + SLAB_FAR_M + 0.1f, 2.0f) == SLAB_OUT, "beyond the slab");
    return failures;
}

static int32_t test_slab_look_fades_and_ghosts(void) {
    int32_t failures = 0;
    const float tolerance = 1e-4f;
    Camera camera = { { 20, 20, 0 }, { 20, 20, 0 }, 8 };
    ViewScene scene = scene_looking_at(NULL, &camera, (Vec3){ 20, 20, 0 });
    Grid grid = { .cols = SCREEN_COLS + 1, .rows = SCREEN_ROWS + 1 };
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &grid);
    SlabLook focus = view_slab_look(&f, 20, 1.7f), far = view_slab_look(&f, 20 + SLAB_FADE_M, 1.7f);
    SlabLook ghost = view_slab_look(&f, 19, 2.0f), low = view_slab_look(&f, 19, 0.3f);
    CHECK(focus.brightness == 1 && focus.flags == 0, "the focus is drawn at full brightness");
    CHECK(fabsf(far.brightness - 0.5f) < tolerance, "SLAB_FADE_M behind is half brightness");
    CHECK(fabsf(ghost.brightness - GHOST_BRIGHTNESS) < tolerance && ghost.flags == CELL_GHOST,
          "a ghost is dim and flagged");
    CHECK(low.brightness == 1 && low.flags == 0, "a low thing in front is drawn as it is");
    return failures;
}

/* looking down, a standing figure's head is nearer the camera than its feet and no cell is
 * farther than the feet; from the side every cell is at the figure's y */
static int32_t test_figure_depth_runs_from_its_feet_towards_its_head(void) {
    int32_t failures = 0;
    const float tolerance_m = 1e-3f;
    Vec3 feet_at = { 20.03f, 20.01f, 0.3f }, head_at = { 20.03f, 20.01f, 0.3f + FIGURE_HEIGHT_M };
    Camera camera = { feet_at, feet_at, 8 };
    ViewScene scene = scene_looking_at(NULL, &camera, feet_at);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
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
        CHECK(fabsf(farthest_m - feet.depth_m) < tolerance_m,
              "the bottom row is at the feet's depth");
        CHECK(nearest_m >= head.depth_m - tolerance_m && nearest_m <= head.depth_m + row_step_m,
              "the top row is within a row of the head's depth");
    }
    view_out_free(&out);
    return failures;
}

static int32_t test_figures_hide_each_other_in_any_draw_order(void) {
    int32_t failures = 0;
    Camera camera = { { 20, 20, 0 }, { 20, 20, 0 }, 16 };
    ViewScene scene = scene_looking_at(NULL, &camera, (Vec3){ 20, 20, 0 });
    FigureBox near_box = { { 20, 19.5f, 0 }, 0.3f, 1.0f, 1, 0 };
    FigureBox far_box = { { 20.2f, 20.2f, 0 }, 0.3f, 1.7f, 0.5f, 0 };
    ViewOut a, b;
    if (!view_out_init(&a, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    if (!view_out_init(&b, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        view_out_free(&a);
        return failures;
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
        CHECK(single > ink_count(&b.fine),
              "the two boxes overlap without one hiding the other whole");
        draw_figure_box(&b.fine, &f, near_box);
        CHECK(grid_hash(&a.fine) == grid_hash(&b.fine),
              "near first or far first: the same picture");
    }
    view_out_free(&a);
    view_out_free(&b);
    return failures;
}

/* scrolling the camera by one world cell must move a ghost's dots with it, not across it */
static int32_t test_ghost_pattern_is_locked_to_the_world(void) {
    int32_t failures = 0;
    const float cpm = 8;
    Vec3 focus = { 20, 20, 0 };
    FigureBox ghost = { { 20.4f, 19, 0 }, 0.3f, 2.0f, GHOST_BRIGHTNESS, CELL_GHOST };
    ViewOut here, scrolled;
    if (!view_out_init(&here, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    if (!view_out_init(&scrolled, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        view_out_free(&here);
        return failures;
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
    CHECK(drawn > 0 && moved_with_the_world == drawn,
          "every ghost cell is the same world cell after the scroll");
    CHECK(touching == 0, "ghost cells are dots: none has a neighbour beside or below it");
    int32_t box_cells = 0;
    ghost.flags = 0;
    grid_clear(&scrolled.fine);
    draw_figure_box(&scrolled.fine, &f, ghost);
    box_cells = ink_count(&scrolled.fine);
    CHECK(drawn * 2 >= box_cells - 1 && drawn * 2 <= box_cells + 1,
          "a ghost keeps every other cell");
    view_out_free(&here);
    view_out_free(&scrolled);
    return failures;
}

/* a low figure in the wall's shadow is gone; close in front of the wall, where her head is
 * drawn over its face, and on top of it, she is whole */
static int32_t test_topdown_wall_hides_a_figure_behind_it_only(void) {
    int32_t failures = 0;
    static World wall, level;
    world_init_level(&level);
    world_init_wall(&wall);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Shot low = { VIEW_TOPDOWN, ZOOM_CPM[zoom], LOW_HEIGHT_M };
        Shot tall = { VIEW_TOPDOWN, ZOOM_CPM[zoom], FIGURE_HEIGHT_M };
        Vec3 behind = { 40, WALL_NORTH_POST + 1.3f, 0 };
        Vec3 in_front = { 40, WALL_SOUTH_POST - 1.1f, 0 };
        Vec3 on_top = { 40, WALL_SOUTH_POST + 1.0f, WALL_HEIGHT_M };
        int32_t whole = bare_figure_cells(tall, &out);
        CHECK(draw_one_figure(&level, tall, (Vec3){ 40, 40, 0 }, &out) == whole,
              "a figure on level ground is whole");
        CHECK(draw_one_figure(&wall, low, behind, &out) == 0,
              "a low figure right behind the wall is hidden");
        CHECK(draw_one_figure(&wall, tall, in_front, &out) == whole,
              "a figure close in front of the wall is whole");
        CHECK(draw_one_figure(&wall, tall, on_top, &out) == whole,
              "a figure standing on the wall is whole");
    }
    view_out_free(&out);
    return failures;
}

/* walking slowly over the hill along its north-south line, on the slope facing the camera and
 * on the one facing away, the ground she stands on never cuts into her: not in either view, not
 * at any zoom, so nothing flickers at her feet */
static int32_t test_figure_walking_over_the_hill_is_never_cut(void) {
    int32_t failures = 0;
    static World hill;
    world_init(&hill, 1);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    for (int32_t shot_index = 0; shot_index < VIEW_KIND_COUNT * ZOOM_STEPS; shot_index++) {
        Shot shot = { (ViewKind)(shot_index / ZOOM_STEPS), ZOOM_CPM[shot_index % ZOOM_STEPS],
                      FIGURE_HEIGHT_M };
        int32_t whole = bare_figure_cells(shot, &out);
        int32_t cut_into = 0;
        for (float y = HILL_Y_M - 8; y < HILL_Y_M + 8; y += WALK_STEP_M) {
            Vec3 feet = { HILL_X_M, y, terrain_height(&hill.terrain, HILL_X_M, y) };
            cut_into += draw_one_figure(&hill, shot, feet, &out) != whole;
        }
        CHECK(cut_into == 0, "a figure on the hill is never cut by the ground under it");
    }
    view_out_free(&out);
    return failures;
}

static int32_t test_side_block_hides_shins_and_a_tall_post_is_a_ghost(void) {
    int32_t failures = 0;
    static World w;
    world_init_level(&w);
    Vec3 focus = { 40, 40, 0 };
    const float block_y_m = focus.y - 1.5f, post_y_m = focus.y - 1.0f;
    world_add_entity(&w, focus, FIGURE_RADIUS_M, FIGURE_HEIGHT_M);
    world_add_entity(&w, (Vec3){ focus.x, block_y_m, 0 }, 0.5f, 0.5f);
    world_add_entity(&w, (Vec3){ focus.x, post_y_m, 0 }, 0.1f, 2.0f);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    Camera camera = { focus, focus, 16 };
    ViewScene scene = scene_looking_at(&w, &camera, focus);
    view_draw(VIEW_SIDE, &scene, &out);
    ViewFrame f = view_frame_make(VIEW_SIDE, &scene, &out.world);
    ScreenPos shin = view_project(&f, (Vec3){ focus.x + 0.25f, focus.y, 0.25f });
    CellPos shin_cell = { floor_to_int(shin.col * FINE_SCALE),
                          floor_to_int(shin.row * FINE_SCALE) };
    CHECK(out.fine.depth_m[shin_cell.col + shin_cell.row * out.fine.cols] == block_y_m,
          "the low block in front covers her shins");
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
    CHECK(ghost_cells > 0 && hers > 0 && other == 0,
          "across the tall post in front, ghost cells and her own cells alternate");
    view_out_free(&out);
    return failures;
}

/* the focus stands on the 3 m wall; someone 5 m behind it on the low ground is below the cut */
static int32_t test_side_ground_at_the_cut_hides_what_is_behind_and_below(void) {
    int32_t failures = 0;
    static World w;
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        world_init_wall(&w);
        Vec3 focus = { 40, WALL_SOUTH_POST + 1.0f, WALL_HEIGHT_M }, behind = { 40, focus.y + 5, 0 };
        world_add_entity(&w, behind, FIGURE_RADIUS_M, FIGURE_HEIGHT_M);
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&w, &camera, focus);
        view_draw(VIEW_SIDE, &scene, &out);
        CHECK(ink_count(&out.fine) == 0, "side: lower ground behind the cut does not show through");
        w.ents[0].pos.z = w.ents[0].prev.z = WALL_HEIGHT_M + 2;
        view_draw(VIEW_SIDE, &scene, &out);
        CHECK(ink_count(&out.fine) > 0, "side: the same figure lifted above the cut is drawn");
    }
    view_out_free(&out);
    return failures;
}

/* a low thing in front of the focus stands in front of the cross-section too */
static int32_t test_side_ground_at_the_cut_leaves_what_is_in_front(void) {
    int32_t failures = 0;
    static World w;
    world_init_level(&w);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    Shot shot = { VIEW_SIDE, 16, LOW_HEIGHT_M };
    Vec3 focus = { 40, 40, 0 }, in_front = { 40, focus.y - 1, 0 };
    int32_t whole = bare_figure_cells(shot, &out);
    CHECK(draw_one_figure(&w, shot, focus, &out) == whole, "side: the focus's own feet are whole");
    w.nents = 0;
    world_add_entity(&w, in_front, FIGURE_RADIUS_M, LOW_HEIGHT_M);
    Camera camera = { focus, focus, shot.cpm };
    ViewScene scene = scene_looking_at(&w, &camera, focus);
    view_draw(VIEW_SIDE, &scene, &out);
    CHECK(whole > 0 && ink_count(&out.fine) == whole, "side: the cut hides nothing in front of it");
    view_out_free(&out);
    return failures;
}

/* she stands on the low ground south of the hill; someone low just past its crest is gone,
 * someone on the slope facing her is there */
static int32_t test_side_hill_further_back_hides_who_is_behind_it(void) {
    int32_t failures = 0;
    static World hill;
    world_init(&hill, 1);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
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
        CHECK(ink_count(&out.fine) == 0, "side: a low figure past the crest is hidden");
        hill.ents[0].pos.y = hill.ents[0].prev.y = near_slope_y_m; /* the same height there */
        view_draw(VIEW_SIDE, &scene, &out);
        CHECK(ink_count(&out.fine) > 0, "side: on the slope facing her it is drawn");
    }
    view_out_free(&out);
    return failures;
}

static int32_t test_side_land_behind_shows_only_what_rises_above_the_cut(void) {
    int32_t failures = 0;
    static World hill, level;
    world_init(&hill, 1);
    world_init_level(&level);
    ViewOut out;
    if (!view_out_init(&out, SCREEN_COLS, SCREEN_ROWS)) {
        CHECK(false, "view_out_init");
        return failures;
    }
    Vec3 focus = { HILL_X_M, HILL_Y_M - 20, 0 };
    for (int32_t zoom = 0; zoom < ZOOM_STEPS; zoom++) {
        Camera camera = { focus, focus, ZOOM_CPM[zoom] };
        ViewScene scene = scene_looking_at(&level, &camera, focus);
        view_draw(VIEW_SIDE, &scene, &out);
        int32_t behind = 0, off_the_land = 0;
        for (int32_t i = 0; i < out.world.cols * out.world.rows; i++) {
            behind += out.world.cells[i].glyph != GLYPH_NONE && out.world.depth_m[i] > focus.y;
        }
        CHECK(behind == 0, "side: level land behind the cut adds no cell");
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
        CHECK(behind > 0, "side: the hill further back rises above the cut");
        CHECK(off_the_land == 0, "side: its cells carry the depth of the land they show");
    }
    view_out_free(&out);
    return failures;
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

static void world_init_level(World *w) {
    world_init(w, 1);
    memset(w->terrain.height, 0, sizeof w->terrain.height);
    w->terrain.min_height_m = 0;
    w->terrain.max_height_m = 0;
}

static void world_init_wall(World *w) {
    world_init_level(w);
    for (int32_t y = WALL_SOUTH_POST; y <= WALL_NORTH_POST; y++) {
        for (int32_t x = 0; x < TERRAIN_W; x++) {
            w->terrain.height[x + y * TERRAIN_W] = WALL_HEIGHT_M;
        }
    }
    w->terrain.max_height_m = WALL_HEIGHT_M;
}
