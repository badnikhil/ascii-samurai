#include "check.h"

#include <math.h>
#include <stdlib.h>

#include "clock.h"
#include "sim.h"
#include "stones.h"

#define POSTS 48
#define START_X_M 10.0f
#define START_Y_M 21.0f
#define HAND_HEIGHT_M 1.5f
#define ARM_M (0.3f + STONE_RADIUS_M + 0.01f) /* just outside the thrower */
#define LONG_ENOUGH_S 30

typedef struct {
    Sim sim; /* level ground; the hero stands at the start and throws */
    Camera camera;
    ViewOut out;
} Meadow;

typedef struct { /* what is drawn on the figure grid */
    int32_t cells, left, top, right, bottom;
    Vec2 middle;
} Ink;

static bool meadow_setup(Meadow *fixture);
static void meadow_teardown(Meadow *fixture);
static void step_times(Meadow *meadow, int32_t steps);
static void throw(Meadow *meadow, Vec2 aim, float charge_s);
static BodyId stone(const Meadow *meadow, int32_t n);
static Entity *thrower(Meadow *meadow);
static ViewFrame frame_of(const Meadow *meadow, ViewKind view);
static void draw_stones(Meadow *meadow, ViewKind view, const ViewFrame *frame);
static Ink ink_of(const Grid *g);
static void check_drawn_half_way(Meadow *meadow, ViewKind view);
static int32_t inked_cells(const Grid *g);

static const Vec2 EAST = { 1, 0 }, NORTH = { 0, 1 };

FIXTURE(Meadow, meadow_setup, meadow_teardown)

/* 45 degrees up: a tap leaves at 4 m/s, a full charge (1 s or more) at 12, half of it at 8 */
TEST_F(Meadow, throw_speed_grows_with_the_charge) {
    const float charge_s[] = { 0, 0.5f, 1, 5 }, speed_mps[] = { 4, 8, 12, 12 };
    for (int32_t i = 0; i < 4; i++) {
        throw(fixture, NORTH, charge_s[i]);
        CHECK_NEAR(fixture->sim.bodies.vel_x[stone(fixture, i)], 0, 0);
        CHECK_NEAR(fixture->sim.bodies.vel_y[stone(fixture, i)], speed_mps[i] / sqrtf(2), 1e-5);
        CHECK_NEAR(fixture->sim.bodies.vel_z[stone(fixture, i)], speed_mps[i] / sqrtf(2), 1e-5);
    }
}

TEST_F(Meadow, stone_leaves_the_hand_with_the_throwers_velocity_added) {
    thrower(fixture)->vel = (Vec3){ 3, -2, 1 };
    throw(fixture, EAST, 0);
    Vec3 hand = bodies_pos_at(&fixture->sim.bodies, stone(fixture, 0), 1);
    float each_way_mps = 4 / sqrtf(2);
    CHECK_NEAR(hand.x, START_X_M + ARM_M, 1e-5);
    CHECK_NEAR(hand.y, START_Y_M, 0);
    CHECK_NEAR(hand.z, HAND_HEIGHT_M, 1e-6);
    CHECK_NEAR(fixture->sim.bodies.vel_x[stone(fixture, 0)], 3 + each_way_mps, 1e-5);
    CHECK_NEAR(fixture->sim.bodies.vel_y[stone(fixture, 0)], -2, 0);
    CHECK_NEAR(fixture->sim.bodies.vel_z[stone(fixture, 0)], 1 + each_way_mps, 1e-5);
}

/* The scripted camera looks at the thrower; the stone is drawn round the place where view_project
 * puts its centre half way between two steps, in both views. */
TEST_F(Meadow, stone_is_drawn_between_its_last_two_positions_from_above) {
    check_drawn_half_way(fixture, VIEW_TOPDOWN);
}

TEST_F(Meadow, stone_is_drawn_between_its_last_two_positions_from_the_side) {
    check_drawn_half_way(fixture, VIEW_SIDE);
}

/* Close by, 128 cells per metre: a ball fills pi/4 of the square round it. The light comes from
 * above and from the west, and no part is as bright as her white clothes. */
TEST_F(Meadow, stone_is_round_grey_and_lit_from_above_and_the_west) {
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        throw(fixture, EAST, 0);
        fixture->camera.cells_per_metre = 128;
        fixture->camera.look_at.z = fixture->camera.prev_look_at.z = HAND_HEIGHT_M;
        const ViewFrame frame = frame_of(fixture, (ViewKind)view);
        const Grid *fine = &fixture->out.fine;
        draw_stones(fixture, (ViewKind)view, &frame);
        const Ink ink = ink_of(fine);
        const int32_t cols = ink.right - ink.left + 1, rows = ink.bottom - ink.top + 1;
        CHECK_NEAR(cols, 0.1 * 256, 1.5);
        CHECK_NEAR(rows, 0.1 * 128 * (view == VIEW_SIDE ? 1 : 1.22), 1.5);
        CHECK_REL((float)ink.cells / (float)(cols * rows), 0.785, 0.1);
        const int32_t middle_row = (ink.top + ink.bottom) / 2 * fine->cols;
        const int32_t middle_col = (ink.left + ink.right) / 2;
        const Cell west = fine->cells[middle_row + ink.left + 3];
        const Cell east = fine->cells[middle_row + ink.right - 3];
        const Cell top = fine->cells[middle_col + (ink.top + 2) * fine->cols];
        const Cell bottom = fine->cells[middle_col + ink.bottom * fine->cols];
        CHECK(west.g > east.g + 5);
        const Cell facing = fine->cells[middle_row + middle_col];
        CHECK(view == VIEW_SIDE ? top.g > bottom.g + 20 : facing.g > bottom.g + 20);
        CHECK(facing.g < 100 && bottom.g > 20);
        CHECK(abs(facing.r - facing.b) < 15);
        int32_t part_cells = 0; /* of the upper edge */
        for (int32_t i = 0; i < fine->cols * fine->rows; i++) {
            part_cells +=
                fine->cells[i].glyph >= GLYPH_BLOCK_1 && fine->cells[i].glyph < GLYPH_BLOCK_8;
        }
        CHECK(part_cells > cols / 2);
    }
}

/* a hand's breadth in front of her and high up, where a tree would be drawn see-through */
TEST_F(Meadow, stone_in_front_of_her_is_whole) {
    throw(fixture, EAST, 0);
    Bodies *b = &fixture->sim.bodies;
    const ViewFrame frame = frame_of(fixture, VIEW_SIDE);
    draw_stones(fixture, VIEW_SIDE, &frame);
    const uint32_t beside_her = grid_hash(&fixture->out.fine);
    b->pos_y[stone(fixture, 0)] = b->prev_y[stone(fixture, 0)] = START_Y_M - 0.1f;
    draw_stones(fixture, VIEW_SIDE, &frame);
    CHECK_INT(grid_hash(&fixture->out.fine), beside_her);
}

/* far out it is one speck, and a map has none */
TEST_F(Meadow, stone_is_a_cell_far_out_and_nothing_on_a_map) {
    throw(fixture, EAST, 0);
    fixture->camera.cells_per_metre = 4;
    ViewFrame frame = frame_of(fixture, VIEW_TOPDOWN);
    draw_stones(fixture, VIEW_TOPDOWN, &frame);
    const int32_t specks = inked_cells(&fixture->out.fine);
    CHECK(specks == 1 || specks == 2);
    fixture->camera.cells_per_metre = 1;
    frame = frame_of(fixture, VIEW_TOPDOWN);
    draw_stones(fixture, VIEW_TOPDOWN, &frame);
    CHECK_INT(inked_cells(&fixture->out.fine), 0);
}

/* through view_draw, as the game does it */
TEST_F(Meadow, both_views_show_the_stones) {
    ViewScene scene = { .sim = &fixture->sim,
                        .camera = &fixture->camera,
                        .alpha = 1,
                        .focus = fixture->camera.look_at };
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        view_draw((ViewKind)view, &scene, &fixture->out);
        int32_t without = inked_cells(&fixture->out.fine);
        throw(fixture, EAST, 1);
        step_times(fixture, 12);
        view_draw((ViewKind)view, &scene, &fixture->out);
        CHECK(inked_cells(&fixture->out.fine) > without);
        step_times(fixture, LONG_ENOUGH_S * SIM_HZ); /* it rolls out of the picture */
    }
}

TEST_F(Meadow, hash_sees_a_throw_and_which_body_a_stone_is) {
    Stones *stones = &fixture->sim.stones;
    uint32_t empty = stones_hash(stones);
    throw(fixture, EAST, 0);
    uint32_t thrown = stones_hash(stones);
    CHECK(thrown != empty);
    stones->ids[0]++;
    CHECK(stones_hash(stones) != thrown);
}

/* the side view shows a slab of the world: a stone far in front of the focus is not in it */
TEST_F(Meadow, side_view_leaves_out_a_stone_in_front_of_the_slab) {
    throw(fixture, EAST, 0);
    fixture->sim.bodies.pos_y[stone(fixture, 0)] = fixture->sim.bodies.prev_y[stone(fixture, 0)] =
        START_Y_M - 2 * SLAB_NEAR_M;
    ViewFrame frame = frame_of(fixture, VIEW_SIDE);
    grid_clear(&fixture->out.fine);
    stones_draw_side(&fixture->sim.stones, &fixture->sim.bodies, &frame, &fixture->out);
    CHECK_INT(inked_cells(&fixture->out.fine), 0);
}

TEST_F(Meadow, thrown_stone_comes_to_rest_on_the_ground_ahead) {
    throw(fixture, EAST, 1);
    step_times(fixture, LONG_ENOUGH_S * SIM_HZ);
    CHECK_INT(fixture->sim.bodies.awake_count, 1);
    Vec3 lies_at = bodies_pos_at(&fixture->sim.bodies, stone(fixture, 0), 1);
    CHECK_NEAR(lies_at.z, STONE_RADIUS_M, 1e-5);
    CHECK_NEAR(lies_at.y, START_Y_M, 0);
    CHECK(lies_at.x > START_X_M + 15); /* the flight alone is 16 m */
}

/* a wall 0.4 m ahead of her: the stone starts on her side of it and stays there */
TEST_F(Meadow, a_stone_thrown_at_a_wall_right_ahead_does_not_start_behind_it) {
    Shape wall = shape_wall((Vec3){ START_X_M + 0.42f, START_Y_M, 0 }, (Vec2){ 0.02f, 2 }, 3);
    colliders_add(&fixture->sim.colliders, &wall, &SURFACE_WOOD);
    throw(fixture, EAST, 1);
    CHECK(fixture->sim.bodies.pos_x[stone(fixture, 0)] <=
          START_X_M + 0.4f - STONE_RADIUS_M + 1e-3f);
    step_times(fixture, 2 * SIM_HZ);
    CHECK(fixture->sim.bodies.pos_x[stone(fixture, 0)] < START_X_M + 0.4f);
}

TEST_F(Meadow, newest_stone_replaces_the_oldest) {
    for (int32_t i = 0; i < STONES_MAX; i++) {
        throw(fixture, EAST, 0);
        step_times(fixture, 1);
    }
    throw(fixture, EAST, 0);
    CHECK_INT(fixture->sim.bodies.count, 1 + STONES_MAX);
    CHECK_NEAR(bodies_pos_at(&fixture->sim.bodies, stone(fixture, 0), 1).x, START_X_M + ARM_M,
               1e-5);
    CHECK(bodies_pos_at(&fixture->sim.bodies, stone(fixture, 1), 1).x > START_X_M);
    throw(fixture, EAST, 0); /* and then the second oldest */
    CHECK_INT(fixture->sim.bodies.count, 1 + STONES_MAX);
    CHECK_NEAR(bodies_pos_at(&fixture->sim.bodies, stone(fixture, 1), 1).x, START_X_M + ARM_M,
               1e-5);
}

static bool meadow_setup(Meadow *fixture) {
    Sim *sim = &fixture->sim;
    if (!sim_init_with_terrain(sim, &(SimConfig){ .seed = 1 }, POSTS, POSTS)) {
        return false;
    }
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ START_X_M, START_Y_M, 0 }, 0.3f, 1.7f));
    Vec3 look_at = { START_X_M, START_Y_M, 0 };
    fixture->camera = (Camera){ look_at, look_at, 16 };
    return view_out_init(&fixture->out, 160, 60);
}

static void meadow_teardown(Meadow *fixture) {
    view_out_free(&fixture->out);
    sim_shutdown(&fixture->sim);
}

static Entity *thrower(Meadow *meadow) {
    return &meadow->sim.world.ents[meadow->sim.hero_entity];
}

static void throw(Meadow *meadow, Vec2 aim, float charge_s) {
    StoneThrow how = { thrower(meadow), aim, charge_s };
    stones_throw(&meadow->sim.stones, &how, &meadow->sim.bodies, &meadow->sim.colliders);
}

/* the nth stone thrown */
static BodyId stone(const Meadow *meadow, int32_t n) {
    return meadow->sim.stones.ids[n % STONES_MAX];
}

static void step_times(Meadow *meadow, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        Input nothing = input_neutral();
        sim_step(&meadow->sim, &nothing);
    }
}

static ViewFrame frame_of(const Meadow *meadow, ViewKind view) {
    ViewScene scene = { .sim = &meadow->sim,
                        .camera = &meadow->camera,
                        .alpha = 0.5f,
                        .focus = meadow->camera.look_at };
    return view_frame_make(view, &scene, &meadow->out.world);
}

static void check_drawn_half_way(Meadow *meadow, ViewKind view) {
    throw(meadow, EAST, 1);
    step_times(meadow, 12);
    const Bodies *b = &meadow->sim.bodies;
    Vec3 half_way = { (b->prev_x[stone(meadow, 0)] + b->pos_x[stone(meadow, 0)]) / 2, START_Y_M,
                      (b->prev_z[stone(meadow, 0)] + b->pos_z[stone(meadow, 0)]) / 2 };
    ViewFrame frame = frame_of(meadow, view);
    draw_stones(meadow, view, &frame);
    const ScreenPos at = view_project(&frame, half_way);
    const Ink ink = ink_of(&meadow->out.fine);
    CHECK(ink.cells >= 4 && ink.cells <= 12); /* 0.1 m is 3.2 cells wide and 1.6 to 2 tall */
    CHECK_NEAR(ink.middle.x, at.col * FINE_SCALE, 0.6);
    CHECK_NEAR(ink.middle.y, at.row * FINE_SCALE, 0.8);
}

static void draw_stones(Meadow *meadow, ViewKind view, const ViewFrame *frame) {
    grid_clear(&meadow->out.fine);
    if (view == VIEW_SIDE) {
        stones_draw_side(&meadow->sim.stones, &meadow->sim.bodies, frame, &meadow->out);
    } else {
        stones_draw_topdown(&meadow->sim.stones, &meadow->sim.bodies, frame, &meadow->out);
    }
}

static Ink ink_of(const Grid *g) {
    Ink ink = { .left = g->cols, .top = g->rows, .right = -1, .bottom = -1 };
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        if (g->cells[i].glyph != GLYPH_NONE) {
            const int32_t col = i % g->cols, row = i / g->cols;
            ink.cells++;
            ink.left = col < ink.left ? col : ink.left;
            ink.right = col > ink.right ? col : ink.right;
            ink.top = row < ink.top ? row : ink.top;
            ink.bottom = row > ink.bottom ? row : ink.bottom;
            ink.middle = vec2_add(ink.middle, (Vec2){ (float)col + 0.5f, (float)row + 0.5f });
        }
    }
    ink.middle = vec2_scale(ink.middle, 1 / fmaxf((float)ink.cells, 1));
    return ink;
}

static int32_t inked_cells(const Grid *g) {
    int32_t inked = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        inked += g->cells[i].glyph != GLYPH_NONE;
    }
    return inked;
}
