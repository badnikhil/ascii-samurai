/* scene pins, through its keys: what its legend promises does happen; and how props are drawn */
#include "check.h"

#include <math.h>

#include "colliders_draw.h"
#include "rng.h"
#include "scene.h"

#define CELLS_PER_METRE 16.0f

typedef struct {
    Scene scene;
    ViewOut out;
} Pins;

static bool pins_setup(Pins *fixture);
static void pins_teardown(Pins *fixture);
static void press_and_run(Pins *pins, int32_t key, int32_t steps);
static int32_t stones_out_of_place(const Sim *sim);
static int32_t inked_cells(const Grid *g);

FIXTURE(Pins, pins_setup, pins_teardown)

/* each at 9 m/s straight at its post: 0.4 s later none has got past the second row */
TEST_F(Pins, every_stone_of_the_fan_is_turned_away_by_its_post) {
    press_and_run(fixture, 0, SIM_HZ * 2 / 5);
    const Sim *sim = &fixture->scene.sim;
    REQUIRE(sim->stones.thrown == 7);
    int32_t turned_back = 0;
    for (int32_t i = 0; i < 7; i++) {
        turned_back += sim->bodies.vel_x[sim->stones.ids[i]] < 5;
    }
    CHECK_INT(turned_back, 7);
}

/* equal masses at 4 m/s each, e = 0.83: they part at 3.32, less a little drag */
TEST_F(Pins, the_two_stones_head_on_come_back_the_way_they_came) {
    press_and_run(fixture, 1, SIM_HZ / 2);
    const Sim *sim = &fixture->scene.sim;
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[0]], -3.32, 0.03);
    CHECK_NEAR(sim->bodies.vel_x[sim->stones.ids[1]], 3.32, 0.03);
}

TEST_F(Pins, the_stones_in_the_pen_and_the_pyramid_come_to_rest) {
    press_and_run(fixture, 2, 6 * SIM_HZ);
    press_and_run(fixture, 3, 3 * SIM_HZ);
    const Sim *sim = &fixture->scene.sim;
    CHECK_INT(sim->bodies.awake_count, 1); /* the hero */
    /* ten balls in three layers: the top one is two layers of sqrt(8/3) radii up */
    float top_m = sim->bodies.pos_z[sim->stones.ids[29]];
    CHECK_NEAR(top_m, STONE_RADIUS_M * (1 + 2 * 1.63299f), 1e-3);
}

/* a quarter of a minute twice, in which she walks, stands, jumps and throws at random among the
 * scene's own stones: none sinks, flies off or ends up nowhere */
TEST_F(Pins, no_stone_is_lost_in_a_game_played_at_random) {
    Rng rng;
    rng_seed(&rng, 5);
    int32_t lost = 0;
    for (int32_t game = 0; game < 2; game++) {
        press_and_run(fixture, 2 + game % 2, 1);
        Input in = input_neutral();
        for (int32_t i = 0; i < 15 * SIM_HZ; i++) {
            bool changes = rng_unit(&rng) < 0.05f;
            float angle = TAU_F * rng_unit(&rng);
            if (changes) {
                bool stands = rng_unit(&rng) < 0.4f;
                in.aim = (Vec2){ cosf(angle), sinf(angle) };
                in.move = stands ? (Vec2){ 0, 0 } : in.aim;
                in.held[ACT_RUN] = rng_unit(&rng) < 0.3f;
            }
            in.throw_charge_s = rng_unit(&rng);
            in.released[ACT_THROW] = rng_unit(&rng) < 0.03f;
            in.pressed[ACT_JUMP] = rng_unit(&rng) < 0.01f;
            scene_step(&fixture->scene, &in);
            lost += stones_out_of_place(&fixture->scene.sim);
        }
    }
    CHECK(fixture->scene.sim.stones.thrown > 50);
    CHECK_INT(lost, 0);
}

/* a wall 2 m long to the north and one post, both 1 m high, from above and from the side */
TEST_F(Pins, a_prop_is_drawn_where_it_stands_and_a_plain_collider_is_not) {
    Sim *sim = &fixture->scene.sim;
    const Vec3 at = { 48, 64, 0 };
    Colliders lone;
    REQUIRE(colliders_init(&lone, 4));
    Shape wall = shape_wall(at, (Vec2){ 0.1f, 1 }, 1);
    ColliderId plain = colliders_add(&lone, &wall, &SURFACE_WOOD);
    const Vec3 focus = { 48, 62, 0 }; /* in front of it: no ghost */
    const Camera camera = { focus, focus, CELLS_PER_METRE };
    ViewScene scene = { .sim = sim, .camera = &camera, .alpha = 1, .focus = focus };
    for (int32_t view = 0; view < VIEW_KIND_COUNT; view++) {
        ViewFrame frame = view_frame_make((ViewKind)view, &scene, &fixture->out.world);
        void (*draw)(const Colliders *, const Terrain *, const ViewFrame *, ViewOut *) =
            view == VIEW_SIDE ? colliders_draw_side : colliders_draw_topdown;
        grid_clear(&fixture->out.fine);
        draw(&lone, &sim->terrain, &frame, &fixture->out);
        CHECK_INT(inked_cells(&fixture->out.fine), 0);
        lone.items[plain].is_prop = true;
        draw(&lone, &sim->terrain, &frame, &fixture->out);
        lone.items[plain].is_prop = false;
        /* 7 cells wide (0.2 m of 32 a metre). Side: 1 m of 16 rows. Above: 2 m of ground and
         * 0.7 m for the height, give or take a row at each end */
        float rows = (float)inked_cells(&fixture->out.fine) / 7;
        CHECK_NEAR(rows, view == VIEW_SIDE ? 16 : 2.7f * 16, 1.1);
        ScreenPos foot = view_project(&frame, (Vec3){ 48, view == VIEW_SIDE ? 64 : 63.0f, 0.5f });
        int32_t col = floor_to_i32(foot.col * FINE_SCALE);
        int32_t row = floor_to_i32(foot.row * FINE_SCALE);
        const Grid *fine = &fixture->out.fine;
        CHECK(fine->cells[col + row * fine->cols].glyph != GLYPH_NONE);
    }
    colliders_shutdown(&lone);
}

static bool pins_setup(Pins *fixture) {
    SceneConfig config = { scene_find("pins"), { .seed = 1 }, VIEW_TOPDOWN, CELLS_PER_METRE };
    return view_out_init(&fixture->out, 160, 60) && scene_init(&fixture->scene, &config);
}

static void pins_teardown(Pins *fixture) {
    scene_shutdown(&fixture->scene);
    view_out_free(&fixture->out);
}

static void press_and_run(Pins *pins, int32_t key, int32_t steps) {
    Input in = input_neutral();
    in.pressed[ACT_DEBUG_SCENE_1 + key] = true;
    for (int32_t i = 0; i < steps; i++) {
        scene_step(&pins->scene, &in);
        in = input_neutral();
    }
}

/* a position that is not a number is out of place too */
static int32_t stones_out_of_place(const Sim *sim) {
    int32_t out = 0;
    for (int32_t i = 0; i < sim->stones.thrown && i < STONES_MAX; i++) {
        Vec3 at = bodies_pos_at(&sim->bodies, sim->stones.ids[i], 1);
        bool is_near = fabsf(at.x) < 300 && fabsf(at.y) < 300;
        out += !(is_near && at.z > STONE_RADIUS_M - 1e-3f && at.z < 20);
    }
    return out;
}

static int32_t inked_cells(const Grid *g) {
    int32_t inked = 0;
    for (int32_t i = 0; i < g->cols * g->rows; i++) {
        inked += g->cells[i].glyph != GLYPH_NONE;
    }
    return inked;
}
