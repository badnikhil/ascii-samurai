/* what bodies did to grass, as both views show it */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "grass_bodies.h"
#include "grass_draw.h"
#include "grass_fixture.h"
#include "grass_trail.h"
#include "sim.h"
#include "view.h"

#define POSTS 32
#define SCREEN_COLS 160
#define SCREEN_ROWS 60
#define CPM 16.0f
#define LENGTH_CM 60

static const Vec3 LOOK_AT = { 16.3f, 15.2f, 0 };

typedef struct {
    Sim sim; /* level ground, the same grass everywhere */
    ViewOut out;
} Trail;

static bool trail_setup(Trail *fixture);
static void trail_teardown(Trail *fixture);
static ViewFrame draw(Trail *trail, ViewKind view);
static ViewFrame draw_at(Trail *trail, ViewKind view, float alpha);
static void leave_one_tuft(const Trail *trail, GroundCell cell);
static int32_t highest_ink(const Grid *grid);
static bool is_upright(uint8_t glyph);
static bool is_flat(uint8_t glyph);
static void set_everywhere(const Trail *trail, uint8_t *field, uint8_t value);
static double flat_share(const Grid *fine);
static int32_t inked(const Grid *grid);
static double deepest_ink_in(const Grid *fine, const ViewFrame *frame, const GrassObstacle *post);

FIXTURE(Trail, trail_setup, trail_teardown)

/* laid to the east they are flat strokes in both views; fewer of them when only some lie */
TEST_F(Trail, shoots_that_lie_are_flat_strokes) {
    const Grass *grass = &fixture->sim.grass;
    for (int32_t view = 0; view < 2; view++) {
        set_everywhere(fixture, grass->lying, 0);
        draw(fixture, (ViewKind)view);
        CHECK(flat_share(&fixture->out.fine) < 0.05);
        set_everywhere(fixture, grass->lying, grass_lying_level(0.4f));
        draw(fixture, (ViewKind)view);
        const double some = flat_share(&fixture->out.fine);
        set_everywhere(fixture, grass->lying, UINT8_MAX);
        draw(fixture, (ViewKind)view);
        const double all = flat_share(&fixture->out.fine);
        printf("    flat strokes: %.2f with 0.4 lying, %.2f with all\n", some, all);
        CHECK(some > 0.15 && some < 0.75 * all);
        CHECK(all > 0.5);
    }
}

/* laid to the north they are upright strokes from above */
TEST_F(Trail, shoots_lie_the_way_that_is_kept_of_them) {
    const Grass *grass = &fixture->sim.grass;
    set_everywhere(fixture, grass->lying, UINT8_MAX);
    double upright[2];
    for (int32_t k = 0; k < 2; k++) {
        set_everywhere(fixture, grass->lying_way, k == 0 ? 0 : grass_way_code((Vec2){ 0, 1 }));
        draw(fixture, VIEW_TOPDOWN);
        const Grid *fine = &fixture->out.fine;
        int32_t count = 0;
        for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
            count += is_upright(fine->cells[i].glyph);
        }
        upright[k] = (double)count / inked(fine);
    }
    printf("    upright strokes: %.2f laid east, %.2f laid north\n", upright[0], upright[1]);
    CHECK(upright[0] < 0.1);
    CHECK(upright[1] > 0.5);
}

/* half of the shoots down is some of every tuft, not all of every other one */
TEST_F(Trail, some_shoots_of_a_tuft_lie_while_others_stand) {
    Grass *grass = &fixture->sim.grass;
    set_everywhere(fixture, grass->lying, grass_lying_level(0.4f));
    for (int32_t n = 0; n < 8; n++) {
        const GroundCell middle = ground_cell_of((Vec2){ LOOK_AT.x, LOOK_AT.y });
        leave_one_tuft(fixture, (GroundCell){ middle.ix - 4 + n, middle.iy });
        draw(fixture, VIEW_TOPDOWN);
        const double flat = flat_share(&fixture->out.fine);
        CHECK(flat > 0.05 && flat < 0.9);
    }
}

/* A tread on one tuft: nothing jumps in the picture, and in half a second 7 in 10 are down. At its
 * first moment a step shows what the step before it showed at its last. */
TEST_F(Trail, trodden_shoots_go_down_in_the_picture_without_a_jump) {
    Grass *grass = &fixture->sim.grass;
    const GroundCell cell = ground_cell_of((Vec2){ LOOK_AT.x, LOOK_AT.y });
    const GrassTread foot = { .at_m = ground_cell_centre(cell),
                              .half_width_m = 0.15f,
                              .pressure_pa = 36e3f };
    const GrassTouch touch = { .terrain = &fixture->sim.terrain,
                               .treads = &foot,
                               .tread_count = 1 };
    Grid *fine = &fixture->out.fine;
    const size_t bytes = (size_t)(fine->cols * fine->rows) * sizeof *fine->cells;
    Cell *before = malloc(bytes);
    REQUIRE(before != NULL);
    leave_one_tuft(fixture, cell);
    grass_pluck(grass, (Vec2){ 0, 0 });
    for (int32_t i = 0; i < 40; i++) {
        grass_step_bodies(grass, &touch, SIM_DT_S);
        draw_at(fixture, VIEW_TOPDOWN, 0);
        CHECK(i == 0 || memcmp(before, fine->cells, bytes) == 0);
        draw(fixture, VIEW_TOPDOWN);
        memcpy(before, fine->cells, bytes);
        CHECK(i != 1 || flat_share(fine) < 0.05);
    }
    CHECK(flat_share(fine) > 0.3);
    free(before);
}

/* a leg went over the tuft three steps ago and is a metre further now */
TEST_F(Trail, tuft_that_a_leg_let_go_is_still_bent_in_the_picture) {
    Grass *grass = &fixture->sim.grass;
    const GroundCell cell = ground_cell_of((Vec2){ LOOK_AT.x, LOOK_AT.y });
    const Vec2 foot = ground_cell_centre(cell);
    leave_one_tuft(fixture, cell);
    grass_pluck(grass, (Vec2){ 0, 0 });
    grass->step = GRASS_PATH_STEPS;
    for (uint32_t ago = 0; ago < 12; ago++) {
        const uint32_t step = (grass->step - ago) % GRASS_PATH_STEPS;
        grass->path[step][0] = (GrassPlace){ { foot.x + 1 - 0.33f * (float)ago, foot.y }, 0.2f };
        grass->path_count[step] = 1;
    }
    grass->obstacles[0] = (GrassObstacle){
        .at_m = grass->path[0][0].at_m, .centre_up_m = 0.2f, .radius_m = 0.2f, .is_post = true
    };
    draw(fixture, VIEW_SIDE);
    const double stands = highest_ink(&fixture->out.fine);
    grass->obstacle_count = 1;
    draw(fixture, VIEW_SIDE);
    const double bent = highest_ink(&fixture->out.fine);
    printf("    the highest ink is in row %.0f, and in row %.0f after the leg\n", stands, bent);
    CHECK(bent > stands);
}

/* a row of trodden tufts between standing ones, seen past those that stand before it */
TEST_F(Trail, track_shows_between_the_grass_in_both_views) {
    const Grass *grass = &fixture->sim.grass;
    const GroundCell middle = ground_cell_of((Vec2){ LOOK_AT.x, LOOK_AT.y });
    for (int32_t row = 0; row < 2; row++) {
        memset(grass->lying + ground_index(&fixture->sim.ground, 0, middle.iy - row),
               grass_lying_level(0.35f), (size_t)fixture->sim.ground.cols);
    }
    /* flat cells over each other in a column of the picture, on average */
    static const double LEAST[] = { [VIEW_TOPDOWN] = 3.9, [VIEW_SIDE] = 0.73 };
    for (int32_t view = 0; view < 2; view++) {
        draw(fixture, (ViewKind)view);
        const Grid *fine = &fixture->out.fine;
        const double thick = flat_share(fine) * inked(fine) / fine->cols;
        printf("    view %d: the track is %.2f cells thick\n", view, thick);
        CHECK(thick > LEAST[view]);
    }
}

TEST_F(Trail, worn_grass_is_thinner_until_the_bare_ground_shows) {
    const Grass *grass = &fixture->sim.grass;
    draw(fixture, VIEW_TOPDOWN);
    const int32_t thick = inked(&fixture->out.fine);
    set_everywhere(fixture, grass->wear, 128);
    draw(fixture, VIEW_TOPDOWN);
    CHECK_NEAR((double)inked(&fixture->out.fine) / thick, 0.6, 0.1); /* they hide each other */
    set_everywhere(fixture, grass->wear, UINT8_MAX);
    draw(fixture, VIEW_TOPDOWN);
    CHECK_INT(inked(&fixture->out.fine), 0);
    CHECK_INT(fixture->out.world.cells[0].g, 90);
}

/* the ground under a tuft of which 6 in 10 shoots lie has the colour of the mat, not of the shade
 */
TEST_F(Trail, flat_shoots_cover_the_ground) {
    draw(fixture, VIEW_TOPDOWN);
    CHECK_NEAR(fixture->out.world.cells[0].r, 100 * 0.2, 1);
    set_everywhere(fixture, fixture->sim.grass.lying, grass_lying_level(0.6f));
    draw(fixture, VIEW_TOPDOWN);
    const Cell mat = fixture->out.world.cells[0];
    CHECK_NEAR(mat.r, 44, 1);
    CHECK_NEAR(mat.g, 84, 1);
    CHECK_NEAR(mat.b, 34, 1);
}

/* what is solid hides the shoots that lie behind it: from the side all but those south of it */
TEST_F(Trail, track_is_not_seen_through_a_stone) {
    Grid *fine = &fixture->out.fine;
    const Grass *grass = &fixture->sim.grass;
    set_everywhere(fixture, grass->lying, UINT8_MAX);
    set_everywhere(fixture, grass->lying_way, 0);
    const GroundRect all = ground_bounds(&fixture->sim.ground);
    const GroundCell middle = ground_cell_of((Vec2){ LOOK_AT.x, LOOK_AT.y });
    const int32_t north = ground_index(&fixture->sim.ground, all.ix0, middle.iy + 1);
    memset(grass->cover, 0, (size_t)north);
    const ViewFrame frame = draw(fixture, VIEW_SIDE);
    grid_clear(fine);
    draw_figure_box(
        fine, &frame,
        (FigureBox){ .feet = LOOK_AT, .radius_m = 0.2f, .height_m = 0.4f, .brightness = 1 });
    const int32_t before = inked(fine);
    REQUIRE(before > 20);
    grass_draw_side(grass, &fixture->sim.terrain, &frame, &fixture->out);
    int32_t left = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        const uint8_t glyph = fine->cells[i].glyph;
        left += glyph == '#' - GLYPH_FIRST || glyph == '@' - GLYPH_FIRST;
    }
    CHECK_INT(left, before);
}

/* one trodden cell: its mat fades out towards all eight around it */
TEST_F(Trail, mat_fades_out_over_the_next_cells_on_every_side) {
    const Grass *grass = &fixture->sim.grass;
    const GroundCell cell = ground_cell_of((Vec2){ LOOK_AT.x, LOOK_AT.y });
    const Vec2 middle = ground_cell_centre(cell);
    grass->lying[ground_index(&fixture->sim.ground, cell.ix, cell.iy)] = UINT8_MAX;
    const ViewFrame frame = draw(fixture, VIEW_TOPDOWN);
    for (int32_t corner = 0; corner < 4; corner++) {
        const float east = corner % 2 == 0 ? -0.05f : 0.05f,
                    north = corner / 2 == 0 ? -0.05f : 0.05f;
        const ScreenPos at = view_project(&frame, (Vec3){ middle.x + east, middle.y + north, 0 });
        const Grid *world = &fixture->out.world;
        const Cell seen = world->cells[(int32_t)at.col + (int32_t)at.row * world->cols];
        CHECK(seen.g > seen.r); /* the bare shade is 20, 18, 16 */
    }
}

/* from the side, where the depth of a cell of a blade is how far north it is */
TEST_F(Trail, no_blade_is_drawn_through_a_leg) {
    Grass *grass = &fixture->sim.grass;
    const GrassObstacle leg = { .at_m = { LOOK_AT.x, LOOK_AT.y + 0.1f },
                                .centre_up_m = 0.2f,
                                .radius_m = 0.2f,
                                .is_post = true };
    const ViewFrame frame = draw(fixture, VIEW_SIDE);
    const double without = deepest_ink_in(&fixture->out.fine, &frame, &leg);
    grass->obstacles[0] = leg;
    grass->obstacle_count = 1;
    draw(fixture, VIEW_SIDE);
    const double with = deepest_ink_in(&fixture->out.fine, &frame, &leg);
    printf("    ink %.3f m inside a leg without contact, %.3f m with it\n", without, with);
    CHECK(without > 0.1);
    CHECK(with < 0.045); /* a figure cell and a half */
}

/* The picture is between two steps: at its first moment a leg that goes at 12 m/s is still 20 cm
 * back, and the grass has to keep clear of it there. */
TEST_F(Trail, blades_keep_clear_of_where_a_leg_is_in_the_picture) {
    Grass *grass = &fixture->sim.grass;
    const GrassObstacle now = { .at_m = { LOOK_AT.x, LOOK_AT.y + 0.1f },
                                .vel_mps = { 12, 0, 0 },
                                .centre_up_m = 0.12f,
                                .radius_m = 0.12f,
                                .is_post = true };
    grass->obstacles[0] = now;
    grass->obstacle_count = 1;
    for (int32_t k = 0; k < 2; k++) {
        GrassObstacle seen = now;
        seen.at_m.x -= (float)(1 - k) * 12 * SIM_DT_S;
        const ViewFrame frame = draw_at(fixture, VIEW_SIDE, (float)k);
        CHECK(deepest_ink_in(&fixture->out.fine, &frame, &seen) < 0.045);
    }
}

/* a line of tufts that the wind bends into a leg 0.4 m away */
TEST_F(Trail, blade_that_reaches_a_leg_from_afar_stops_at_it) {
    Grass *grass = &fixture->sim.grass;
    const GroundCell cell = ground_cell_of((Vec2){ LOOK_AT.x, LOOK_AT.y + 0.1f });
    const Vec2 foot = ground_cell_centre(cell);
    const GrassObstacle leg = {
        .at_m = { foot.x + 0.4f, foot.y }, .centre_up_m = 0.15f, .radius_m = 0.15f, .is_post = true
    };
    set_everywhere(fixture, grass->cover, 0);
    const GroundRect all = ground_bounds(&fixture->sim.ground);
    for (int32_t iy = all.iy0; iy < all.iy1; iy++) {
        grass->cover[ground_index(&fixture->sim.ground, cell.ix, iy)] = UINT8_MAX;
    }
    grass_pluck(grass, (Vec2){ 1.0f, 0 });
    const ViewFrame frame = draw(fixture, VIEW_SIDE);
    const double without = deepest_ink_in(&fixture->out.fine, &frame, &leg);
    printf("    ink %.3f m inside without contact\n", without);
    CHECK(without > 0.08);
    grass->obstacles[0] = leg;
    grass->obstacle_count = 1;
    draw(fixture, VIEW_SIDE);
    CHECK(deepest_ink_in(&fixture->out.fine, &frame, &leg) < 0.045);
}

static bool trail_setup(Trail *fixture) {
    if (!sim_init_with_terrain(&fixture->sim, &(SimConfig){ .seed = 5 }, POSTS, POSTS) ||
        !view_out_init(&fixture->out, SCREEN_COLS, SCREEN_ROWS)) {
        return false;
    }
    fixture->sim.grass.is_sown = true;
    plant_evenly(&fixture->sim.grass, LENGTH_CM, LENGTH_CM);
    sim_step(&fixture->sim, &(Input){ 0 });
    return true;
}

static void trail_teardown(Trail *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

static ViewFrame draw(Trail *trail, ViewKind view) {
    return draw_at(trail, view, 1);
}

static void leave_one_tuft(const Trail *trail, GroundCell cell) {
    set_everywhere(trail, trail->sim.grass.cover, 0);
    trail->sim.grass.cover[ground_index(&trail->sim.ground, cell.ix, cell.iy)] = UINT8_MAX;
}

/* the grass alone, over ground of one colour; alpha: how much of the last step is over */
static ViewFrame draw_at(Trail *trail, ViewKind view, float alpha) {
    const Camera camera = { LOOK_AT, LOOK_AT, CPM };
    const ViewScene scene = { &trail->sim, &camera, alpha, LOOK_AT, 0 };
    Grid *world = &trail->out.world;
    grid_clear(world);
    grid_clear(&trail->out.fine);
    const ViewFrame frame = view_frame_make(view, &scene, world);
    if (view == VIEW_SIDE) {
        grass_draw_side(&trail->sim.grass, &trail->sim.terrain, &frame, &trail->out);
        return frame;
    }
    for (int32_t i = 0; i < world->cols * world->rows; i++) {
        world->cells[i] = cell_of('.', (Rgb){ 100, 90, 80 });
        world->depth_m[i] = frame.origin.y - ((float)(i / world->cols) + 0.5f) / frame.rpm;
    }
    grass_shade_ground(&trail->sim.grass, &frame, world);
    grass_draw_topdown(&trail->sim.grass, &trail->sim.terrain, &frame, &trail->out);
    return frame;
}

static void set_everywhere(const Trail *trail, uint8_t *field, uint8_t value) {
    memset(field, value, (size_t)trail->sim.ground.cols * (size_t)trail->sim.ground.rows);
}

static double flat_share(const Grid *fine) {
    int32_t flat = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        const uint8_t glyph = fine->cells[i].glyph;
        flat += is_flat(glyph);
    }
    return (double)flat / inked(fine);
}

/* its row */
static int32_t highest_ink(const Grid *grid) {
    int32_t i = 0;
    while (i < grid->cols * grid->rows - 1 && grid->cells[i].glyph == GLYPH_NONE) {
        i++;
    }
    return i / grid->cols;
}

static bool is_upright(uint8_t glyph) {
    return glyph == GLYPH_STROKE_BAR || glyph == '|' - GLYPH_FIRST;
}

/* a line, or from the side a block of half a cell */
static bool is_flat(uint8_t glyph) {
    return glyph == GLYPH_BOX_H || glyph == '_' - GLYPH_FIRST || glyph == GLYPH_BLOCK_1 + 3;
}

static int32_t inked(const Grid *grid) {
    int32_t count = 0;
    for (int32_t i = 0; i < grid->cols * grid->rows; i++) {
        count += grid->cells[i].glyph != GLYPH_NONE;
    }
    return count;
}

/* how far inside the upright part of the post the middle of a drawn cell is */
static double deepest_ink_in(const Grid *fine, const ViewFrame *frame, const GrassObstacle *post) {
    double deepest = 0;
    for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
        if (fine->cells[i].glyph == GLYPH_NONE) {
            continue;
        }
        const Vec3 at = view_unproject(
            frame, (ScreenPos){ ((float)(i % fine->cols) + 0.5f) / FINE_SCALE,
                                ((float)(i / fine->cols) + 0.5f) / FINE_SCALE, fine->depth_m[i] });
        const double off = hypot((double)(at.x - post->at_m.x), (double)(at.y - post->at_m.y));
        if (at.z > post->centre_up_m) {
            deepest = fmax(deepest, (double)post->radius_m - off);
        }
    }
    return deepest;
}
