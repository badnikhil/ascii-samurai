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
#define POST_CELLS (10 * 20) /* the post from above: ceil(2 x 0.15 m x 32) by 1.7 m x 0.7 x 16 */
#define SHIFTS 7             /* places of hers within a cell */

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
static int32_t unhidden_ink(Stage *stage, ViewKind kind, Vec3 hero);
static int32_t lowest_ink(const Grid *grid);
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
            CHECK_NEAR(grid_snap(feet.col * HERO_SCALE).scroll, 0.5f, 1e-3f);
            CHECK_NEAR(grid_snap(feet.row * HERO_SCALE).scroll, 0.5f, 1e-3f);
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
    CellPos hers = { 5 * HERO_SCALE, 5 * HERO_SCALE }, beside = { 7 * HERO_SCALE, 5 * HERO_SCALE };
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

/* her cells are smaller than a figure's: several lie over one, at different depths */
TEST_F(Stage, no_cell_of_hers_hides_another) {
    ViewOut *out = &fixture->out;
    const Cell ink = cell_of('x', (Rgb){ 9, 9, 9 });
    for (int32_t i = 0; i < 6 * HERO_SCALE; i++) {
        grid_put_depth(&out->hero, (CellPos){ 30 + i, 20 }, 5 + 0.3f * (float)(i % HERO_SCALE),
                       ink);
    }
    grid_put_depth(&out->fine,
                   (CellPos){ 30 * FINE_SCALE / HERO_SCALE, 20 * FINE_SCALE / HERO_SCALE }, 9, ink);
    view_resolve_occlusion(out);
    CHECK_INT(ink_count(&out->hero), 6 * HERO_SCALE);
    CHECK_INT(ink_count(&out->fine), 0);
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
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        for (int32_t i = 0; i < SHIFTS; i++) {
            Vec3 at = { 60 + (float)i * 0.013f, 50 + (float)i * 0.029f, 0 };
            Ink ink = draw_pair(fixture, (ViewKind)view, at, (Vec2){ 100, 0 });
            CHECK_INT(ink.hero, unhidden_ink(fixture, (ViewKind)view, at));
            CHECK(ink.hero > 100); /* half a square metre of her, over 1 / 32 by 1 / 16 m cells */
            CHECK_INT(ink.others, 0);
        }
    }
}

/* half a metre apart, so that no hand of hers reaches past the post */
TEST_F(Stage, post_in_front_covers_her_and_post_behind_is_covered) {
    for (int32_t i = 0; i < SHIFTS; i++) {
        Vec3 at = { 60 + (float)i * 0.013f, 50, 0 };
        Ink in_front = draw_pair(fixture, VIEW_TOPDOWN, at, (Vec2){ 0, -0.5f });
        const int32_t whole = unhidden_ink(fixture, VIEW_TOPDOWN, at);
        CHECK(in_front.hero < whole - 40);
        CHECK_INT(in_front.others, POST_CELLS);
        Ink behind = draw_pair(fixture, VIEW_TOPDOWN, at, (Vec2){ 0, 0.5f });
        CHECK_INT(behind.hero, whole);
        CHECK(behind.others < POST_CELLS - 40);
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

/* half hidden behind the wall she shows down to the row that any other figure in her place does */
TEST_F(Stage, wall_hides_as_much_of_her_as_of_an_ordinary_figure) {
    ground_wall(&fixture->sim);
    const ViewOut *out = &fixture->out;
    for (int32_t i = 0; i < SHIFTS; i++) {
        Vec3 at = { 60, WALL_NORTH_POST + 1.3f + (float)i * 0.029f, 0 };
        Ink ink = draw_pair(fixture, VIEW_TOPDOWN, at, (Vec2){ 100, 0 });
        CHECK(ink.hero > 0 && ink.hero < unhidden_ink(fixture, VIEW_TOPDOWN, at));
        draw_pair(fixture, VIEW_TOPDOWN, at, (Vec2){ 100, 0 });
        float hers = ((float)lowest_ink(&out->hero) / HERO_SCALE - out->hero_scroll.y) * FINE_SCALE;
        sim_set_hero(&fixture->sim, SIM_NO_HERO);
        Camera camera = { at, at, CPM };
        ViewScene scene = { .sim = &fixture->sim, .camera = &camera, .alpha = 1, .focus = at };
        view_draw(VIEW_TOPDOWN, &scene, &fixture->out);
        float ordinary = (float)lowest_ink(&out->fine) - out->scroll.y * FINE_SCALE;
        /* the wall's edge falls on whole world cells, two of her rows */
        CHECK_NEAR(hers, ordinary, FINE_SCALE);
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

/* her layer alone, with nothing drawn that could hide a part of it */
static int32_t unhidden_ink(Stage *stage, ViewKind kind, Vec3 hero) {
    ViewOut *out = &stage->out;
    Vec3 look_at = { hero.x + 0.02f, hero.y - 0.03f, hero.z };
    Camera camera = { look_at, look_at, CPM };
    ViewScene scene = { .sim = &stage->sim, .camera = &camera, .alpha = 1, .focus = hero };
    ViewFrame frame = view_frame_make(kind, &scene, &out->world);
    grid_clear(&out->hero);
    view_draw_hero(&scene, &frame, out);
    int32_t ink = ink_count(&out->hero);
    grid_clear(&out->hero);
    return ink;
}

static int32_t lowest_ink(const Grid *grid) {
    int32_t i = grid->cols * grid->rows - 1;
    while (i > 0 && grid->cells[i].glyph == GLYPH_NONE) {
        i--;
    }
    return i / grid->cols;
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
    Vec2 apart = vec2_scale(vec2_sub(out->hero_scroll, out->scroll), HERO_SCALE);
    const int32_t across = HERO_SCALE + 1; /* so many of her cells meet a world cell each way */
    int32_t ink = 0;
    for (int32_t row = 0; row < world->rows; row++) {
        for (int32_t col = 0; col < world->cols; col++) {
            int32_t covered = 0;
            for (int32_t i = 0; i < across * across; i++) {
                CellPos at = { floor_to_i32((float)(col * HERO_SCALE) + apart.x) + i % across,
                               floor_to_i32((float)(row * HERO_SCALE) + apart.y) + i / across };
                covered += grid_contains(hero, at) &&
                           hero->cells[at.col + at.row * hero->cols].glyph != GLYPH_NONE;
            }
            const uint8_t glyph = world->cells[col + row * world->cols].glyph;
            ink += covered == across * across && glyph != GLYPH_NONE && glyph != GLYPH_PAPER;
        }
    }
    return ink;
}
