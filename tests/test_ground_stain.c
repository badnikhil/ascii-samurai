/* A whole ground system in miniature, built the way every one on the grid is: one field, a step
 * over the active rect and a closed-form catch_up. It is a stain that fades to 1/e in 20 game
 * minutes, and it proves what every such system relies on: ground that slept ends up like ground
 * that was stepped. */
#include "check.h"

#include <math.h>

#include "ground.h"

#define COLS 512 /* the grid is x 0..128 m, y 0..96 m */
#define ROWS 384
#define ASLEEP_STEPS 600 /* a step is a second of calendar at the default time scale */
#define TAU_S 1200.0
#define FADE_TOLERANCE 1e-3

static const Vec2 FOCUS_WEST = { 32.0f, 24.0f }; /* active rect x 0..64 m */
static const Vec2 FOCUS_EAST = { 48.0f, 24.0f }; /* active rect x 16..80 m */
static const Vec2 SLEEPER = { 8.0f, 24.0f };     /* awake only with the west focus */
static const Vec2 WAKER = { 40.0f, 24.0f };      /* awake with both */

typedef struct {
    SimClock clock;
    GroundGrid grid;
    float *stain; /* ground field, 0..1 */
} Stained;

static bool stained_setup(Stained *fixture);
static void stained_teardown(Stained *fixture);
static void catch_up_stain(void *state, GroundRect tile_rect, float elapsed_calendar_s);
static void fade_rect(Stained *ground, GroundRect rect, float elapsed_s);
static void stain_cell(Stained *ground, Vec2 pos);
static void step_at(Stained *ground, Vec2 focus, int32_t steps);
static float stain_of(const Stained *ground, Vec2 pos);

FIXTURE(Stained, stained_setup, stained_teardown)

TEST_F(Stained, stain_that_slept_equals_one_that_was_stepped) {
    step_at(fixture, FOCUS_WEST, 1);
    stain_cell(fixture, SLEEPER);
    stain_cell(fixture, WAKER);
    step_at(fixture, FOCUS_EAST, ASLEEP_STEPS);
    CHECK_NEAR(stain_of(fixture, SLEEPER), 1, 0); /* a sleeping tile's field is not touched */
    step_at(fixture, FOCUS_WEST, 1);
    CHECK_REL(stain_of(fixture, SLEEPER), stain_of(fixture, WAKER), FADE_TOLERANCE);
    CHECK_NEAR(stain_of(fixture, SLEEPER), exp(-601.0 / TAU_S), FADE_TOLERANCE);
}

TEST_F(Stained, stain_laid_on_sleeping_ground_ages_from_when_it_was_laid) {
    step_at(fixture, FOCUS_WEST, 1);
    step_at(fixture, FOCUS_EAST, ASLEEP_STEPS);
    stain_cell(fixture, SLEEPER);
    CHECK_NEAR(stain_of(fixture, SLEEPER), 1, 0);
    step_at(fixture, FOCUS_EAST, 60);
    step_at(fixture, FOCUS_WEST, 1);
    /* 0.950; aged by the sleep before it was laid as well it would be 0.577 */
    CHECK_NEAR(stain_of(fixture, SLEEPER), exp(-61.0 / TAU_S), FADE_TOLERANCE);
}

static bool stained_setup(Stained *fixture) {
    clock_init(&fixture->clock);
    if (!ground_init(&fixture->grid, (GroundRect){ 0, 0, COLS, ROWS }, &fixture->clock)) {
        return false;
    }
    fixture->stain = ground_field_alloc(&fixture->grid, sizeof *fixture->stain);
    return fixture->stain &&
           ground_layer_register(&fixture->grid, (GroundLayer){ "stain", fixture, catch_up_stain });
}

static void stained_teardown(Stained *fixture) {
    ground_field_free(fixture->stain);
    ground_shutdown(&fixture->grid);
}

/* the closed form of the steps: n of exp(-dt / tau) are exp(-n dt / tau) */
static void catch_up_stain(void *state, GroundRect tile_rect, float elapsed_calendar_s) {
    fade_rect(state, tile_rect, elapsed_calendar_s);
}

static void fade_rect(Stained *ground, GroundRect rect, float elapsed_s) {
    const GroundRect stored = ground_clip(&ground->grid, rect);
    const float keep = (float)exp(-(double)elapsed_s / TAU_S);
    for (int32_t iy = stored.iy0; iy < stored.iy1; iy++) {
        float *cell = ground->stain + ground_index(&ground->grid, stored.ix0, iy);
        for (int32_t col = 0; col < stored.ix1 - stored.ix0; col++) {
            cell[col] *= keep;
        }
    }
}

static void stain_cell(Stained *ground, Vec2 pos) {
    const GroundRect rect = ground_prepare_write(&ground->grid, ground_rect_covering(pos, pos));
    ground->stain[ground_index(&ground->grid, rect.ix0, rect.iy0)] = 1.0f;
}

static void step_at(Stained *ground, Vec2 focus, int32_t steps) {
    for (int32_t i = 0; i < steps; i++) {
        clock_step(&ground->clock);
        ground_step(&ground->grid, focus, &ground->clock);
        fade_rect(ground, ground->grid.active, clock_calendar_dt_s(&ground->clock));
    }
}

static float stain_of(const Stained *ground, Vec2 pos) {
    return ground->stain[ground_index_at(&ground->grid, pos)];
}
