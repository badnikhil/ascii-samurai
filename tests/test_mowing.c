/* Cutting grass through the whole step of the simulation: what sim.c has to call, and hash. */
#include "check.h"

#include <math.h>
#include <string.h>

#include "grass_fixture.h"
#include "sim.h"

#define START_M 64.0f
#define TALL_CM 90
#define BESIDE_HER_M 0.6f /* her legs and hips push nothing there */

typedef struct {
    Sim sim;
    Input in;
} Meadow;

static bool meadow_setup(Meadow *fixture);
static void meadow_teardown(Meadow *fixture);
static void press(Meadow *f, Action key);
static void wait_steps(Meadow *f, int32_t steps);
static void mow(Meadow *f);
static int32_t shortest_cm(const Grass *grass, int32_t *out_cell);

FIXTURE(Meadow, meadow_setup, meadow_teardown)

TEST_F(Meadow, cut_tops_fall_to_the_ground_and_the_stubble_grows_back) {
    mow(fixture);
    Sim *sim = &fixture->sim;
    REQUIRE(sim->clippings.made > 50);
    wait_steps(fixture, 3 * SIM_HZ);
    int32_t lying = 0, cell;
    for (uint32_t i = 0; i < sim->clippings.made; i++) {
        lying += sim->clippings.pieces[i].down_s > 0;
    }
    CHECK_INT(lying, sim->clippings.made);
    const int32_t left_cm = shortest_cm(&sim->grass, &cell);
    CHECK(left_cm < 50);
    clock_set_calendar(&sim->clock, 180, 43200);
    wait_steps(fixture, 1);
    const int32_t early_cm = sim->grass.length_cm[cell];
    clock_set_time_scale(&sim->clock, 3 * 86400);
    wait_steps(fixture, SIM_HZ);
    /* three days of June and July: 30 of 90 cm grow by some 5 cm a day */
    CHECK(sim->grass.length_cm[cell] > early_cm + 8);
}

TEST_F(Meadow, hash_knows_of_the_tops_and_of_the_side_she_mows_from_next) {
    mow(fixture);
    Sim *sim = &fixture->sim;
    const uint32_t before = sim_hash(sim);
    const float was_m = sim->clippings.pieces[7].at.x;
    sim->clippings.pieces[7].at.x += 0.01f;
    CHECK(sim_hash(sim) != before);
    sim->clippings.pieces[7].at.x = was_m;
    CHECK(sim_hash(sim) == before);
    sim->sword.mows_back = !sim->sword.mows_back;
    CHECK(sim_hash(sim) != before);
}

/* shaking it off she swings the blade low beside her, and that is no cut */
TEST_F(Meadow, blade_that_does_not_cut_pushes_the_grass_aside) {
    press(fixture, ACT_SHEATHE);
    const Grass *grass = &fixture->sim.grass;
    const Vec3 her = fixture->sim.world.ents[fixture->sim.hero_entity].pos;
    float fastest_rad_s = 0;
    for (int32_t i = 0; i < SIM_HZ / 2; i++) {
        wait_steps(fixture, 1);
        for (int32_t n = 0; n < 16 * 16; n++) {
            const GroundCell cell = { (int32_t)(4 * START_M) + n % 16 - 8,
                                      (int32_t)(4 * START_M) + n / 16 - 8 };
            const Vec2 off = vec2_sub(ground_cell_centre(cell), (Vec2){ her.x, her.y });
            if (vec2_len(off) > BESIDE_HER_M) {
                const int32_t at = grass_sway_index(grass, cell);
                fastest_rad_s = fmaxf(fastest_rad_s, fabsf(grass->rate_x[at]));
            }
        }
    }
    CHECK(fastest_rad_s > 1);
    CHECK_INT(fixture->sim.clippings.made, 0);
}

static bool meadow_setup(Meadow *fixture) {
    Sim *sim = &fixture->sim;
    if (!sim_init(sim, &(SimConfig){ .seed = 4 })) {
        return false;
    }
    wind_set_mean(&sim->wind, (Vec2){ 0, 0 });
    sim_set_hero(sim, world_add_entity(&sim->world, (Vec3){ START_M, START_M, 0 }, 0.22f, 1.65f));
    fixture->in = input_neutral();
    press(fixture, ACT_ATTACK);
    wait_steps(fixture, 2 * SIM_HZ);
    plant_evenly(&sim->grass, TALL_CM, TALL_CM);
    sim->grass.is_sown = true;
    grass_fields_changed(&sim->grass);
    wait_steps(fixture, SIM_HZ);
    return true;
}

static void meadow_teardown(Meadow *fixture) {
    sim_shutdown(&fixture->sim);
}

static void press(Meadow *f, Action key) {
    f->in.pressed[key] = true;
    wait_steps(f, 1);
}

static void wait_steps(Meadow *f, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        sim_step(&f->sim, &f->in);
        memset(f->in.pressed, 0, sizeof f->in.pressed);
    }
}

static void mow(Meadow *f) {
    f->in.held[ACT_CROUCH] = true;
    press(f, ACT_ATTACK);
    f->in.held[ACT_CROUCH] = false;
    wait_steps(f, SIM_HZ);
}

static int32_t shortest_cm(const Grass *grass, int32_t *out_cell) {
    *out_cell = 0;
    for (int32_t i = 0; i < grass->grid->cols * grass->grid->rows; i++) {
        *out_cell = grass->length_cm[i] < grass->length_cm[*out_cell] ? i : *out_cell;
    }
    return grass->length_cm[*out_cell];
}
