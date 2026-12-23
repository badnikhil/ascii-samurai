/* The hero has a grid of her own, which lies over the other two at any part of a cell: here is who
 * hides whom between them. */
#include "check.h"

#include "sim.h"
#include "view.h"
#include "view_grounds.h"

#define SCREEN_COLS 120
#define SCREEN_ROWS 60
#define CPM 16.0f
#define RADIUS_M 0.3f
#define HEIGHT_M 1.7f
#define POST_RADIUS_M 0.15f
#define WIDTH_CELLS 20 /* her box on the hero grid: ceil(2 x 0.3 m x 32), and in the side view */
#define TALL_CELLS 28  /* ceil(1.7 m x 16) */
#define SHIFTS 7       /* places of hers within a cell */

typedef struct {
    Sim sim;
    ViewOut out;
} Stage;

typedef struct {
    int32_t hero, others;
} Ink;

static bool stage_setup(Stage *fixture);
static void stage_teardown(Stage *fixture);
static Ink draw_pair(Stage *stage, ViewKind kind, Vec3 hero, Vec2 post_offset);
static int32_t ink_count(const Grid *grid);
static int32_t world_ink_behind_her(const ViewOut *out);

FIXTURE(Stage, stage_setup, stage_teardown)

/* What a drawing on her grid can rely on: her feet are always at the same place in a cell, and a
 * point is on the same place of the screen as on the world's grid. */
TEST_F(Stage, hero_frame_moves_the_cells_with_her_and_the_picture_not_at_all) {
    Grid grid = { .cols = SCREEN_COLS + 1, .rows = SCREEN_ROWS + 1 };
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        for (int32_t i = 0; i < SHIFTS; i++) {
            Vec3 at = { 60 + (float)i * 0.013f, 50 + (float)i * 0.029f, (float)i * 0.017f };
            Vec3 look_at = { 61, 50.3f, 0.2f }, hand = { at.x + 0.4f, at.y - 0.1f, at.z + 1.1f };
            Camera camera = { look_at, look_at, CPM };
            ViewScene scene = { .sim = &fixture->sim, .camera = &camera, .alpha = 1, .focus = at };
            ViewFrame world = view_frame_make((ViewKind)view, &scene, &grid);
            ViewFrame hers = view_hero_frame(&world);
            ScreenPos feet = view_project(&hers, at);
            CHECK_NEAR(grid_snap(feet.col * FINE_SCALE).scroll, 1 / 3.0f, 1e-3f);
            CHECK_NEAR(grid_snap(feet.row * FINE_SCALE).scroll, 1 / 3.0f, 1e-3f);
            ScreenPos on_world = view_project(&world, hand), on_hers = view_project(&hers, hand);
            CHECK_NEAR(on_hers.col - hers.scroll.x, on_world.col - world.scroll.x, 1e-3f);
            CHECK_NEAR(on_hers.row - hers.scroll.y, on_world.row - world.scroll.y, 1e-3f);
            CHECK_NEAR(on_hers.depth_m, on_world.depth_m, 0.0);
        }
    }
}

/* the world keeps its patterns still under a gliding zoom: its cells keep their names */
TEST_F(Stage, gliding_frame_has_the_cells_of_the_camera_at_the_end) {
    Grid grid = { .cols = SCREEN_COLS + 1, .rows = SCREEN_ROWS + 1 };
    Vec3 at = { 60.3f, 50.7f, 0.1f };
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        Camera now = { at, at, 11.3f }, end = { at, at, CPM };
        ViewScene scene = { .sim = &fixture->sim, .camera = &now, .alpha = 1, .focus = at };
        ViewScene scene_at_the_end = {
            .sim = &fixture->sim, .camera = &end, .alpha = 1, .focus = at
        };
        ViewFrame gliding = view_frame_gliding((ViewKind)view, &scene, &end, &grid);
        ViewFrame last = view_frame_make((ViewKind)view, &scene_at_the_end, &grid);
        CHECK_INT(gliding.origin_col, last.origin_col);
        CHECK_INT(gliding.origin_row, last.origin_row);
        CHECK_NEAR(gliding.scroll.x, last.scroll.x, 1e-3f);
        CHECK_NEAR(gliding.scroll.y, last.scroll.y, 1e-3f);
        ScreenPos glides = view_project(&gliding, at), rests = view_project(&last, at);
        CHECK_NEAR(glides.col, rests.col, 1e-3f); /* she is where both cameras look */
        CHECK_NEAR(glides.row, rests.row, 1e-3f);
        CHECK_NEAR(gliding.cpm, 11.3f, 0.0);
    }
}

/* feet and the ground they stand on are at the same depth, give or take: then the feet show */
TEST_F(Stage, hero_wins_a_near_tie_with_the_world) {
    ViewOut *out = &fixture->out;
    CellPos hers = { 10, 10 }, beside = { 14, 10 };
    Cell ink = cell_of('x', (Rgb){ 9, 9, 9 });
    grid_put_depth(&out->world, (CellPos){ 5, 5 }, 5, ink);
    grid_put_depth(&out->world, (CellPos){ 7, 5 }, 5, ink);
    grid_put_depth(&out->hero, hers, 5 + DEPTH_EPSILON_M * 0.9f, ink);
    grid_put_depth(&out->hero, beside, 5 + DEPTH_EPSILON_M * 1.1f, ink);
    view_resolve_occlusion(out);
    const Cell *cells = out->hero.cells;
    CHECK_INT(cells[hers.col + hers.row * out->hero.cols].glyph, ink.glyph);
    CHECK_INT(cells[beside.col + beside.row * out->hero.cols].glyph, GLYPH_NONE);
}

/* a flag left behind would darken the sky where she was */
TEST_F(Stage, nothing_of_her_is_left_where_she_was) {
    draw_pair(fixture, VIEW_SIDE, (Vec3){ 60, 50, 0 }, (Vec2){ 100, 0 });
    sim_set_hero(&fixture->sim, SIM_NO_HERO);
    fixture->sim.world.nents = 0;
    Vec3 at = { 60, 50, 0 };
    Camera camera = { at, at, CPM };
    view_draw(VIEW_SIDE,
              &(ViewScene){ .sim = &fixture->sim, .camera = &camera, .alpha = 1, .focus = at },
              &fixture->out);
    const Grid *hero = &fixture->out.hero;
    int32_t left_behind = 0;
    for (int32_t i = 0; i < hero->cols * hero->rows; i++) {
        left_behind += hero->flags[i] != 0 || hero->depth_m[i] < DEPTH_FAR_M;
    }
    CHECK_INT(left_behind, 0);
    CHECK_INT(ink_count(hero), 0);
}

TEST_F(Stage, hero_is_drawn_whole_and_only_on_her_own_grid) {
    for (int32_t i = 0; i < SHIFTS; i++) {
        Vec3 at = { 60 + (float)i * 0.013f, 50 + (float)i * 0.029f, 0 };
        Ink ink = draw_pair(fixture, VIEW_SIDE, at, (Vec2){ 100, 0 });
        /* her lowest rows may sink behind the surface line in front of her */
        CHECK(ink.hero >= WIDTH_CELLS * (TALL_CELLS - 2) && ink.hero <= WIDTH_CELLS * TALL_CELLS);
        CHECK_INT(ink.others, 0);
    }
}

/* From above both are 20 rows tall, she is 20 columns wide and the post 10. A quarter of a metre
 * north or south is 4 rows, so they share 16 rows of 10 columns. */
TEST_F(Stage, post_in_front_covers_her_and_post_behind_is_covered) {
    for (int32_t i = 0; i < SHIFTS; i++) {
        Vec3 at = { 60 + (float)i * 0.013f, 50, 0 };
        Ink in_front = draw_pair(fixture, VIEW_TOPDOWN, at, (Vec2){ 0, -0.25f });
        CHECK_INT(in_front.hero, 20 * 20 - 16 * 10);
        CHECK_INT(in_front.others, 20 * 10);
        Ink behind = draw_pair(fixture, VIEW_TOPDOWN, at, (Vec2){ 0, 0.25f });
        CHECK_INT(behind.hero, 20 * 20);
        CHECK_INT(behind.others, 20 * 10 - 16 * 10);
    }
}

TEST_F(Stage, no_ground_shows_through_her) {
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        for (int32_t i = 0; i < SHIFTS; i++) {
            Vec3 at = { 60 + (float)i * 0.013f, 50 + (float)i * 0.029f, 0 };
            draw_pair(fixture, (ViewKind)view, at, (Vec2){ 100, 0 });
            CHECK_INT(world_ink_behind_her(&fixture->out), 0);
        }
    }
}

/* half hidden behind the wall she shows as much of herself as any other figure in her place does */
TEST_F(Stage, wall_hides_as_much_of_her_as_of_an_ordinary_figure) {
    ground_wall(&fixture->sim);
    for (int32_t i = 0; i < SHIFTS; i++) {
        Vec3 at = { 60, WALL_NORTH_POST + 1.3f + (float)i * 0.029f, 0 };
        Ink ink = draw_pair(fixture, VIEW_TOPDOWN, at, (Vec2){ 100, 0 });
        sim_set_hero(&fixture->sim, SIM_NO_HERO);
        Camera camera = { at, at, CPM };
        ViewScene scene = { .sim = &fixture->sim, .camera = &camera, .alpha = 1, .focus = at };
        view_draw(VIEW_TOPDOWN, &scene, &fixture->out);
        int32_t ordinary = ink_count(&fixture->out.fine);
        CHECK(ordinary > 0 && ordinary < WIDTH_CELLS * 15);
        /* the wall's edge falls on whole world cells, two of her rows */
        CHECK_NEAR((float)ink.hero, (float)ordinary, 2 * WIDTH_CELLS);
    }
}

static bool stage_setup(Stage *fixture) {
    ground_level(&fixture->sim, 0);
    return view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS);
}

static void stage_teardown(Stage *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

/* the hero and a post, seen by a camera that looks past her by a part of a cell */
static Ink draw_pair(Stage *stage, ViewKind kind, Vec3 hero, Vec2 post_offset) {
    World *w = &stage->sim.world;
    w->nents = 0;
    Vec3 post = { hero.x + post_offset.x, hero.y + post_offset.y, hero.z };
    world_add_entity(w, post, POST_RADIUS_M, HEIGHT_M);
    sim_set_hero(&stage->sim, world_add_entity(w, hero, RADIUS_M, HEIGHT_M));
    Vec3 look_at = { hero.x + 0.02f, hero.y - 0.03f, hero.z };
    Camera camera = { look_at, look_at, CPM };
    ViewScene scene = { .sim = &stage->sim, .camera = &camera, .alpha = 1, .focus = hero };
    view_draw(kind, &scene, &stage->out);
    return (Ink){ ink_count(&stage->out.hero), ink_count(&stage->out.fine) };
}

/* of the figures */
static int32_t ink_count(const Grid *grid) {
    int32_t ink = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        const uint8_t glyph = grid->cells[i].glyph;
        ink += glyph != GLYPH_NONE && !is_ground_on_figure_grid(glyph);
    }
    return ink;
}

/* world cells with a glyph that lie wholly under her cells on the screen */
static int32_t world_ink_behind_her(const ViewOut *out) {
    const Grid *hero = &out->hero, *world = &out->world;
    Vec2 apart = vec2_scale(vec2_sub(out->hero_scroll, out->scroll), FINE_SCALE);
    int32_t ink = 0;
    for (int32_t row = 0; row < world->rows; row++) {
        for (int32_t col = 0; col < world->cols; col++) {
            int32_t covered = 0;
            for (int32_t corner = 0; corner < 9; corner++) { /* 3 x 3 cells meet a world cell */
                CellPos at = { floor_to_i32((float)(col * FINE_SCALE) + apart.x) + corner % 3,
                               floor_to_i32((float)(row * FINE_SCALE) + apart.y) + corner / 3 };
                covered += grid_contains(hero, at) &&
                           hero->cells[at.col + at.row * hero->cols].glyph != GLYPH_NONE;
            }
            const uint8_t glyph = world->cells[col + row * world->cols].glyph;
            ink += covered == 9 && glyph != GLYPH_NONE && glyph != GLYPH_PAPER;
        }
    }
    return ink;
}
