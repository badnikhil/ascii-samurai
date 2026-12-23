/* what bodies did to grass, as both views show it */
#include "check.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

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
static void set_everywhere(const Trail *trail, uint8_t *field, uint8_t value);
static double flat_share(const Grid *fine);
static int32_t inked(const Grid *grid);
static double deepest_ink_in(const Grid *fine, const ViewFrame *frame, const GrassObstacle *post);

FIXTURE(Trail, trail_setup, trail_teardown)

/* laid to the east they are flat strokes in both views; half of them when half lie */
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
        CHECK(all > 0.6);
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

/* the ground under shoots that all lie has the colour of the mat, not of the shade */
TEST_F(Trail, flat_shoots_cover_the_ground) {
    draw(fixture, VIEW_TOPDOWN);
    CHECK_NEAR(fixture->out.world.cells[0].r, 100 * 0.2, 1);
    set_everywhere(fixture, fixture->sim.grass.lying, UINT8_MAX);
    draw(fixture, VIEW_TOPDOWN);
    const Cell mat = fixture->out.world.cells[0];
    CHECK_NEAR(mat.r, 22, 1);
    CHECK_NEAR(mat.g, 42, 1);
    CHECK_NEAR(mat.b, 17, 1);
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

/* the grass alone, over ground of one colour */
static ViewFrame draw(Trail *trail, ViewKind view) {
    const Camera camera = { LOOK_AT, LOOK_AT, CPM };
    const ViewScene scene = { &trail->sim, &camera, 1.0f, LOOK_AT, 0 };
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
        flat += glyph == GLYPH_BOX_H || glyph == '_' - GLYPH_FIRST;
    }
    return (double)flat / inked(fine);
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
